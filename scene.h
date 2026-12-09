#pragma once
// Standby scene: sky that follows the real sun, sun and moon crossing behind the mountains,
// twinkling stars at night and the odd bird by day. Only LVGL calls, no ESPHome types.
//
// How it fits together:
//  - The YAML creates the widgets: a page (its background is the sky gradient), a transparent
//    "sky layer" (stars, glow, sun, moon are created in it at runtime), a plain object for the
//    mountains and seven hidden line widgets for the birds. Back to front: sky, mountains, birds.
//  - ESPHome calls scene::tick() twice a second while the standby page is showing. The first call
//    runs init(), which builds the objects and registers the mountain drawing.
//  - Slow things (sky colour, sun and moon position, mountain tint) are recomputed every 10 s in
//    update(). Fast things (twinkling stars, flying birds) run as LVGL animations.
//  - The sun position is calculated from latitude, longitude, day of year and time, so the scene
//    always matches the real sky outside. Nothing here needs the network.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include "lvgl.h"

namespace scene {

// Number of stars; they are scattered once with a fixed seed, so the sky looks the same every night
static const int STARS = 18;
static const int BIRDS = 7;   // largest flock
// All positions are screen pixels on the 320x240 display
static const float HORIZON = 195.0f;   // centre line below which sun and moon are hidden by the mountains
static const float TOP = 42.0f;        // highest centre of the arc
static const int SUN_D = 40;
static const int GLOW_D = 66;
static const int MOON_D = 30;

// Result of the sun calculation for one moment in time
struct Sky {
  float elev;       // sun elevation in degrees
  float rise, set;  // local minutes of the day; rise == set means no sun today
  float noon_elev;  // highest elevation today
  bool polar_day;
};

// Steps: fractional year -> equation of time and declination -> true solar time -> hour angle
// -> elevation. Sunrise and sunset come from the hour angle at which the sun's centre is
// 0.833 degrees below the horizon (refraction plus the sun's radius).
// Simplified NOAA solar position; good to a minute or two, which is plenty here
inline Sky sun_state(float lat, float lon, int doy, float minute, int tz_min) {
  // Doubles on purpose: the formulas lose too much precision in float
  const double rad = M_PI / 180.0;
  const double g = 2.0 * M_PI / 365.0 * (doy - 1 + (minute / 60.0 - 12.0) / 24.0);
  // Equation of time in minutes (sundial versus clock time)
  const double eq = 229.18 * (0.000075 + 0.001868 * cos(g) - 0.032077 * sin(g) - 0.014615 * cos(2 * g) -
                              0.040849 * sin(2 * g));
  // Solar declination in radians (how far north or south the sun stands)
  const double decl = 0.006918 - 0.399912 * cos(g) + 0.070257 * sin(g) - 0.006758 * cos(2 * g) +
                      0.000907 * sin(2 * g) - 0.002697 * cos(3 * g) + 0.00148 * sin(3 * g);
  const double latr = lat * rad;
  const double tst = minute + eq + 4.0 * lon - tz_min;   // true solar time in minutes
  const double ha = (tst / 4.0 - 180.0) * rad;
  // Elevation above the horizon, and the highest elevation reached today (used for the arc height)
  Sky s{};
  s.elev = asin(sin(latr) * sin(decl) + cos(latr) * cos(decl) * cos(ha)) / rad;
  s.noon_elev = 90.0f - fabsf(lat - (float) (decl / rad));
  // c is cos(hour angle at sunrise). Out of range means the sun never sets or never rises.
  const double c = cos(90.833 * rad) / (cos(latr) * cos(decl)) - tan(latr) * tan(decl);
  if (c >= 1.0) {          // polar night
    s.rise = s.set = 720.0f;
  } else if (c <= -1.0) {  // midnight sun
    s.rise = 0.0f;
    s.set = 1440.0f;
    s.polar_day = true;
  } else {
    const double h = acos(c) / rad;
    s.rise = (float) (720.0 - 4.0 * (lon + h) - eq + tz_min);
    s.set = (float) (720.0 - 4.0 * (lon - h) - eq + tz_min);
  }
  return s;
}

// One colour stop of the sky gradient
struct Key {
  float elev;
  uint32_t top, bottom;
};
// Sky colours by sun elevation: night, dusk, golden hour, day
static const Key KEYS[] = {
    {-18, 0x070B1E, 0x141B36}, {-9, 0x101A40, 0x2A2D58}, {-3, 0x1E3266, 0x5E5584},
    {0, 0x29447B, 0x9A7B90},   {5, 0x35609F, 0xD79A78},  {14, 0x4577C4, 0xC4B8C0},
    {30, 0x5593E0, 0xCBE0F3},
};

// Blends two 0xRRGGBB colours; t = 0 gives a, t = 1 gives b
inline uint32_t mix(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0;
  for (int shift = 16; shift >= 0; shift -= 8) {
    const float ca = (a >> shift) & 0xFF, cb = (b >> shift) & 0xFF;
    out |= (uint32_t) lroundf(ca + (cb - ca) * t) << shift;
  }
  return out;
}

// Sky gradient for a sun elevation: interpolates between the two neighbouring KEYS (clamped at both ends)
inline void sky_colors(float elev, uint32_t *top, uint32_t *bottom) {
  const int n = sizeof(KEYS) / sizeof(KEYS[0]);
  if (elev <= KEYS[0].elev) { *top = KEYS[0].top; *bottom = KEYS[0].bottom; return; }
  if (elev >= KEYS[n - 1].elev) { *top = KEYS[n - 1].top; *bottom = KEYS[n - 1].bottom; return; }
  for (int i = 1; i < n; i++) {
    if (elev <= KEYS[i].elev) {
      const float t = (elev - KEYS[i - 1].elev) / (KEYS[i].elev - KEYS[i - 1].elev);
      *top = mix(KEYS[i - 1].top, KEYS[i].top, t);
      *bottom = mix(KEYS[i - 1].bottom, KEYS[i].bottom, t);
      return;
    }
  }
}

// ---------------------------------------------------------------------------------------------
// Objects and state
// ---------------------------------------------------------------------------------------------
// Set once init() has created the objects
static bool ready = false;
// The objects created at runtime. bird[] are the line widgets from the YAML.
static lv_obj_t *glow, *sun, *moon, *star[STARS], *bird[BIRDS];
static int star_dim[STARS];      // 0..100, how far a twinkle has dimmed the star
static float star_level = 0.0f;  // 0..1, how much night there is
// Timestamps (lv_tick_get) of the last update, the next star twinkle and the next flock
static uint32_t last_update = 0, next_twinkle = 0, next_bird = 0;
// Last sky colours applied, so the style is only touched when it changes
static uint32_t last_top = 0xFFFFFFFF, last_bottom = 0xFFFFFFFF;
// Latest sun elevation; decides whether birds may fly
static float sun_elev = -30.0f;

// ---------------------------------------------------------------------------------------------
// Mountains: three ridges drawn as shapes, so they can be tinted freely. Back to front.
// Profiles are the top edge of each ridge as {x, y * 4} relative to the mountain object.
// ---------------------------------------------------------------------------------------------
// Height of the mountain object in pixels (it sits at y = 105 and reaches the bottom of the screen)
static const int MT_H = 135;
static const int16_t BACK[][2] = {{0, 137}, {16, 208}, {25, 228}, {39, 225}, {51, 257}, {55, 248}, {56, 252}, {67, 248}, {80, 164}, {94, 196}, {106, 188}, {120, 120}, {131, 128}, {133, 124}, {139, 156}, {146, 114}, {160, 114}, {174, 62}, {176, 65}, {178, 56}, {180, 56}, {182, 64}, {183, 58}, {185, 61}, {201, 6}, {209, 8}, {211, 1}, {214, 4}, {217, 24}, {219, 18}, {220, 29}, {222, 28}, {224, 42}, {238, 30}, {243, 34}, {247, 48}, {267, 85}, {292, 142}, {307, 204}, {316, 197}, {320, 200}};
static const int16_t MID[][2] = {{0, 320}, {14, 292}, {24, 284}, {39, 252}, {47, 264}, {55, 248}, {56, 252}, {67, 248}, {80, 164}, {94, 196}, {106, 188}, {120, 120}, {131, 128}, {133, 124}, {139, 156}, {141, 156}, {146, 180}, {162, 180}, {173, 160}, {187, 208}, {200, 280}, {208, 256}, {214, 248}, {238, 332}, {254, 364}, {267, 324}, {278, 324}, {287, 316}, {304, 284}, {320, 288}};
static const int16_t FRONT[][2] = {{0, 324}, {14, 296}, {26, 284}, {39, 256}, {52, 276}, {72, 272}, {81, 280}, {90, 300}, {106, 360}, {123, 364}, {133, 384}, {147, 436}, {160, 428}, {171, 460}, {175, 464}, {185, 456}, {200, 416}, {205, 420}, {211, 416}, {212, 420}, {216, 412}, {227, 408}, {239, 376}, {254, 368}, {267, 328}, {278, 328}, {290, 316}, {304, 288}, {320, 292}};

struct Ridge {
  const int16_t (*pts)[2];
  int n;
};
// The three ridges, from the far one to the near one
static const Ridge RIDGES[3] = {
    {BACK, (int) (sizeof(BACK) / sizeof(BACK[0]))},
    {MID, (int) (sizeof(MID) / sizeof(MID[0]))},
    {FRONT, (int) (sizeof(FRONT) / sizeof(FRONT[0]))},
};
// Current colour of each ridge; update() changes them with the time of day
static uint32_t mt_col[3] = {0x44596C, 0x2D3C46, 0x192129};

// True if the area overlaps the part of the screen LVGL is redrawing right now
static bool hits(const lv_area_t &a, const lv_area_t &clip) {
  return a.x2 >= clip.x1 && a.x1 <= clip.x2 && a.y2 >= clip.y1 && a.y1 <= clip.y2;
}

// Draws the mountains. Called by LVGL whenever the object (or part of it) has to be redrawn.
// Each ridge is a polyline of its top edge. For every segment two shapes are drawn:
//   - a rectangle from the lower end of the segment down to the bottom, and
//   - a triangle that fills the wedge between the slanted edge and that rectangle.
// The ridges are painted far to near, so nearer ones cover the farther ones. Shapes outside the
// redraw area are skipped, which keeps small redraws (a passing bird) cheap.
static void mountains_draw(lv_event_t *e) {
  lv_layer_t *layer = lv_event_get_layer(e);
  lv_obj_t *obj = (lv_obj_t *) lv_event_get_target(e);
  lv_area_t oa;
  lv_obj_get_coords(obj, &oa);
  // Only the area that is being redrawn
  const lv_area_t clip = layer->_clip_area;

  lv_draw_rect_dsc_t rd;
  lv_draw_rect_dsc_init(&rd);
  rd.bg_opa = LV_OPA_COVER;
  lv_draw_triangle_dsc_t td;
  lv_draw_triangle_dsc_init(&td);
  td.opa = LV_OPA_COVER;

  for (int k = 0; k < 3; k++) {
    rd.bg_color = td.color = lv_color_hex(mt_col[k]);
    const Ridge &r = RIDGES[k];
    for (int i = 0; i + 1 < r.n; i++) {
      const int x0 = r.pts[i][0], x1 = r.pts[i + 1][0];
      // LVGL takes whole pixels here; the edges are antialiased by the triangle mask
      const int ya = (int) lroundf(r.pts[i][1] / 4.0f), yb = (int) lroundf(r.pts[i + 1][1] / 4.0f);
      const int row = ya > yb ? ya : yb;
      // Solid body below the segment
      lv_area_t body = {(lv_coord_t) (oa.x1 + x0), (lv_coord_t) (oa.y1 + row), (lv_coord_t) (oa.x1 + x1 - 1),
                        (lv_coord_t) oa.y2};
      if (row < MT_H && hits(body, clip)) lv_draw_rect(layer, &rd, &body);
      // Wedge between the slanted edge and the body
      if (ya == yb) continue;
      td.p[0].x = oa.x1 + x0;
      td.p[0].y = oa.y1 + ya;
      td.p[1].x = oa.x1 + x1;
      td.p[1].y = oa.y1 + yb;
      td.p[2].x = ya < yb ? oa.x1 + x0 : oa.x1 + x1;
      td.p[2].y = oa.y1 + row;
      lv_area_t box = {(lv_coord_t) (oa.x1 + x0), (lv_coord_t) (oa.y1 + (ya < yb ? ya : yb)),
                       (lv_coord_t) (oa.x1 + x1), (lv_coord_t) (oa.y1 + row)};
      if (hits(box, clip)) lv_draw_triangle(layer, &td);
    }
  }
}

// Per-bird flight parameters, chosen when a flock starts
struct Flight {
  int dir;
  int base_y;
  int phase;
  float amp;    // height of the up and down wobble
  float wave;   // length of the wobble
};
static Flight flight[BIRDS];

// The two wing positions of a bird (a flat V and an inverted V); swapped every 130 ms
static const lv_point_precise_t WINGS_DOWN[] = {{0, 1}, {6, 6}, {12, 1}};
static const lv_point_precise_t WINGS_UP[] = {{0, 6}, {6, 3}, {12, 6}};

// Creates a plain filled circle (star, sun, glow, moon, crater) that ignores touch and scrolling
inline lv_obj_t *disc(lv_obj_t *parent, int d, uint32_t color, int opa) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_clickable(o, false);
  lv_obj_set_scrollable(o, false);
  lv_obj_set_size(o, d, d);
  lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(o, opa, 0);
  return o;
}

// One-time setup, called by the first tick()
inline void init(lv_obj_t *sky_layer, lv_obj_t *const *birds, lv_obj_t *mountains) {
  // From now on LVGL asks mountains_draw() to paint this object
  lv_obj_add_event_cb(mountains, mountains_draw, LV_EVENT_DRAW_MAIN, nullptr);
  // lv_rand() starts from the same seed after every boot; the idle time before the first standby varies
  lv_rand_set_seed(lv_tick_get() * 2654435761u);
  for (int i = 0; i < BIRDS; i++) bird[i] = birds[i];
  // Stars first, so the sun and moon pass in front of them
  uint32_t seed = 12345;
  for (int i = 0; i < STARS; i++) {
    seed = seed * 1103515245u + 12345u;
    const int x = 4 + (seed >> 16) % 312;
    seed = seed * 1103515245u + 12345u;
    const int y = 4 + (seed >> 16) % 104;
    const int d = (i % 5 == 0) ? 3 : 2;
    star[i] = disc(sky_layer, d, i % 4 == 0 ? 0xFFF1CC : 0xF2F4FF, 0);
    lv_obj_set_pos(star[i], x, y);
  }
  // Creation order is drawing order: glow, sun, then moon
  glow = disc(sky_layer, GLOW_D, 0xFFB45A, 28);
  sun = disc(sky_layer, SUN_D, 0xFFD27A, 255);
  moon = disc(sky_layer, MOON_D, 0xE9EDF7, 255);
  // Three craters make the moon recognisable
  lv_obj_t *crater = disc(moon, 7, 0xC9CFE0, 255);
  lv_obj_set_pos(crater, 7, 6);
  crater = disc(moon, 5, 0xC9CFE0, 255);
  lv_obj_set_pos(crater, 17, 15);
  crater = disc(moon, 4, 0xC9CFE0, 255);
  lv_obj_set_pos(crater, 8, 18);
  // Everything starts hidden; update() shows what is needed
  lv_obj_set_hidden(glow, true);
  lv_obj_set_hidden(sun, true);
  lv_obj_set_hidden(moon, true);

  for (int i = 0; i < BIRDS; i++) {
    lv_obj_set_hidden(bird[i], true);
    lv_line_set_points(bird[i], WINGS_DOWN, 3);
  }
  ready = true;
}

// Sets a star's opacity from the night level and its current twinkle dimming (down to 15 %)
inline void apply_star(int i) {
  const float dim = 1.0f - 0.85f * star_dim[i] / 100.0f;
  lv_obj_set_style_bg_opa(star[i], (lv_opa_t) lroundf(255.0f * star_level * dim), 0);
}

// Animation step: v runs 0 -> 200, the dimming rises to 100 and falls back to 0
inline void twinkle_cb(void *var, int32_t v) {
  for (int i = 0; i < STARS; i++) {
    if (star[i] == var) {
      star_dim[i] = v <= 100 ? v : 200 - v;   // 0 -> 100 -> 0
      apply_star(i);
      return;
    }
  }
}

// Lets one random star dim and brighten again
inline void twinkle() {
  const int i = (int) lv_rand(0, STARS - 1);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, star[i]);
  lv_anim_set_values(&a, 0, 200);
  lv_anim_set_duration(&a, lv_rand(700, 1400));
  lv_anim_set_exec_cb(&a, twinkle_cb);
  lv_anim_start(&a);
}

// Animation step of one bird. v is the horizontal progress 0..352; the position is derived from it:
// flying right starts at x = -16, flying left at x = 336, plus a sine wobble in height.
inline void bird_cb(void *var, int32_t v) {
  for (int i = 0; i < BIRDS; i++) {
    if (bird[i] != var) continue;
    const Flight &f = flight[i];
    const int x = f.dir > 0 ? v - 16 : 336 - v;
    const int y = f.base_y + (int) lroundf(f.amp * sinf(v / f.wave + f.phase));
    lv_obj_set_pos(bird[i], x, y);
    // Time based, so the wing beat does not depend on the frame rate
    lv_line_set_points(bird[i], ((lv_tick_get() / 130 + f.phase) & 1) ? WINGS_UP : WINGS_DOWN, 3);
    return;
  }
}

// Hides a bird once it has left the screen
inline void bird_done(lv_anim_t *a) { lv_obj_set_hidden(static_cast<lv_obj_t *>(a->var), true); }

// A random flock of 1 to 7 birds crosses the screen. They share the direction and roughly the height,
// but each one has its own speed, start delay, wobble and wing beat.
inline void fly() {
  const int count = (int) lv_rand(1, BIRDS);
  const int dir = lv_rand(0, 1) ? 1 : -1;
  const int y0 = (int) lv_rand(26, 92);
  const uint32_t base = lv_rand(8000, 14000);
  for (int i = 0; i < count; i++) {
    flight[i] = {dir, y0 + (int) lv_rand(0, 36) - 18, (int) lv_rand(0, 6), 3.0f + lv_rand(0, 50) / 10.0f,
                 16.0f + lv_rand(0, 160) / 10.0f};
    lv_obj_set_hidden(bird[i], false);
    lv_obj_set_pos(bird[i], dir > 0 ? -16 : 336, flight[i].base_y);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, bird[i]);
    lv_anim_set_values(&a, 0, 352);
    lv_anim_set_duration(&a, base * (85 + lv_rand(0, 30)) / 100);
    lv_anim_set_delay(&a, i == 0 ? 0 : lv_rand(200, 1200) * (uint32_t) i);
    lv_anim_set_exec_cb(&a, bird_cb);
    lv_anim_set_completed_cb(&a, bird_done);
    lv_anim_start(&a);
  }
}

// Sends a flock right now, whatever the time of day. Used by the test button in the YAML.
// Does nothing until the scene has been set up by the first tick().
inline void flock_now() {
  if (ready) fly();
}

// Path of sun or moon: from the left edge up and over to the right edge, behind the mountains at both ends
inline void place(lv_obj_t *obj, int d, float f, float height) {
  const float x = -12.0f + f * 344.0f;
  const float y = HORIZON - height * (HORIZON - TOP) * sinf((float) M_PI * f);
  lv_obj_set_pos(obj, (int) lroundf(x - d / 2.0f), (int) lroundf(y - d / 2.0f));
}

// Slow part of the scene, run every 10 s (and at once when the standby page opens).
// Recomputes the sun, then updates sky, mountains, stars, and sun or moon.
inline void update(lv_obj_t *page, lv_obj_t *mountains, float lat, float lon, int doy, float minute, int tz_min) {
  const Sky s = sun_state(lat, lon, doy, minute, tz_min);
  sun_elev = s.elev;

  // Sky
  uint32_t top = KEYS[0].top, bottom = KEYS[0].bottom;
  sky_colors(s.elev, &top, &bottom);
  if (top != last_top || bottom != last_bottom) {
    lv_obj_set_style_bg_color(page, lv_color_hex(top), 0);
    lv_obj_set_style_bg_grad_color(page, lv_color_hex(bottom), 0);
    lv_obj_set_style_bg_grad_dir(page, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    last_top = top;
    last_bottom = bottom;
  }

  // Mountains: blue-grey by day, deep blue at night. Around sunrise and sunset the sky colour at
  // the horizon bleeds into the ridges, the far ones most (aerial perspective).
  const float dark = fminf(fmaxf((6.0f - s.elev) / 18.0f, 0.0f), 1.0f);
  const float twilight = fminf(fmaxf(1.0f - fabsf(s.elev - 2.0f) / 12.0f, 0.0f), 1.0f);
  static const uint32_t DAY[3] = {0x44596C, 0x2D3C46, 0x192129};
  static const uint32_t NIGHT[3] = {0x1B2438, 0x121A29, 0x090D18};
  static const float HAZE[3] = {0.40f, 0.22f, 0.08f};
  bool changed = false;
  for (int k = 0; k < 3; k++) {
    const uint32_t c = mix(mix(DAY[k], NIGHT[k], dark), bottom, HAZE[k] * twilight);
    if (c != mt_col[k]) {
      mt_col[k] = c;
      changed = true;
    }
  }
  if (changed) lv_obj_invalidate(mountains);

  // Stars come out with the dusk
  star_level = fminf(fmaxf((-s.elev - 3.0f) / 9.0f, 0.0f), 1.0f);
  for (int i = 0; i < STARS; i++) apply_star(i);

  // Sun by day, moon by night
  // Day length in minutes; the sun runs from sunrise (f = 0) to sunset (f = 1)
  const float day_len = s.set - s.rise;
  const bool daytime = s.polar_day || (day_len > 1.0f && minute >= s.rise && minute <= s.set);
  if (daytime) {
    const float f = fminf(fmaxf((minute - s.rise) / day_len, 0.0f), 1.0f);
    // Short winter days get a lower arc, but it must clear the peaks (they reach up to y = 105)
    const float height = fminf(fmaxf(0.74f + 0.26f * (s.noon_elev - 10.0f) / 50.0f, 0.74f), 1.0f);
    place(sun, SUN_D, f, height);
    place(glow, GLOW_D, f, height);
    // Warmer close to the horizon
    const float warm = fminf(fmaxf(s.elev / 14.0f, 0.0f), 1.0f);
    lv_obj_set_style_bg_color(sun, lv_color_hex(mix(0xFF8A3D, 0xFFD97F, warm)), 0);
    lv_obj_set_style_bg_color(glow, lv_color_hex(mix(0xFF7A30, 0xFFC878, warm)), 0);
    lv_obj_set_hidden(sun, false);
    lv_obj_set_hidden(glow, false);
    lv_obj_set_hidden(moon, true);
  } else {
    // The moon takes the same path over the night, from sunset to the next sunrise
    const float night_len = 1440.0f - fmaxf(day_len, 0.0f);
    float since = minute - s.set;
    if (since < 0) since += 1440.0f;
    const float f = fminf(fmaxf(since / night_len, 0.0f), 1.0f);
    // Fixed arc height for the moon
    place(moon, MOON_D, f, 0.85f);
    lv_obj_set_hidden(moon, false);
    lv_obj_set_hidden(sun, true);
    lv_obj_set_hidden(glow, true);
  }
}

// Called twice a second while the standby page is showing
inline void tick(lv_obj_t *page, lv_obj_t *sky_layer, lv_obj_t *const *birds, lv_obj_t *mountains, float lat,
                 float lon, int doy, float minute, int tz_min, bool force) {
  // First call after boot: create the objects
  if (!ready) {
    init(sky_layer, birds, mountains);
    force = true;
  }
#ifdef USE_HOST
  // Desktop simulation: SCENE_MIN=<minute of the day> freezes the time, SCENE_BIRD=1 sends a bird at once
  if (const char *e = getenv("SCENE_MIN")) minute = (float) atof(e);
  static bool bird_sent = false;
  if (!bird_sent && getenv("SCENE_BIRD")) {
    bird_sent = true;
    fly();
  }
#endif
  // Slow part: on request and every 10 s
  const uint32_t now = lv_tick_get();
  if (force || now - last_update >= 10000) {
    update(page, mountains, lat, lon, doy, minute, tz_min);
    last_update = now;
  }
  // A random star twinkles every 0.5 to 1.6 s while it is dark enough for stars
  if (star_level > 0.05f && now >= next_twinkle) {
    twinkle();
    next_twinkle = now + lv_rand(500, 1600);
  }
  // By day a flock appears after a random pause of 10 seconds to 7 minutes
  if (sun_elev > 1.0f) {
    if (next_bird == 0) next_bird = now + lv_rand(10000, 420000);
    if (now >= next_bird) {
      fly();
      next_bird = now + lv_rand(10000, 420000);
    }
  } else {
    next_bird = 0;
  }
}

}  // namespace scene
