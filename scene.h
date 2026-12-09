#pragma once
// Standby scene: sky that follows the real sun, sun and moon crossing behind the mountains,
// twinkling stars at night and the odd bird by day. The weather (clouds, rain, snow, fog,
// lightning) is drawn on top of it. Only LVGL calls, no ESPHome types.
//
// How it fits together:
//  - The YAML creates the widgets: a page (its background is the sky gradient), a transparent
//    "sky layer" (stars, glow, sun, moon are created in it at runtime), a plain object for the
//    mountains and seven hidden line widgets for the birds. Back to front: sky, mountains, birds.
//  - ESPHome calls scene::tick() twice a second while the standby page is showing. The first call
//    runs init(), which builds the objects and registers the mountain drawing.
//  - Slow things (sky colour, sun and moon position, mountain tint) are recomputed every 10 s in
//    update(). Fast things (twinkling stars, flying birds) run as LVGL animations.
//  - The weather comes in as a WMO weather code (as delivered by Open-Meteo). weather_of() turns it
//    into a small recipe (how many clouds, drops, flakes, fog, lightning); apply_weather() builds
//    the objects once and starts their animations, update() tints them with the time of day.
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

// Takes the colour out of c: t = 0 keeps it, t = 1 gives the grey of the same brightness
inline uint32_t desat(uint32_t c, float t) {
  const float l = 0.30f * ((c >> 16) & 0xFF) + 0.59f * ((c >> 8) & 0xFF) + 0.11f * (c & 0xFF);
  const uint32_t g = (uint32_t) lroundf(l);
  return mix(c, (g << 16) | (g << 8) | g, t);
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
// Weather
// ---------------------------------------------------------------------------------------------
static const int MAX_CLOUDS = 5;
static const int MAX_DROPS = 32;   // rain drops or snow flakes share one pool

// What a weather code looks like
struct Weather {
  int clouds;    // number of clouds, 0..MAX_CLOUDS
  float cover;   // 0..1, how closed the sky is: dims sun, moon and stars and greys the sky
  float dark;    // 0..1, how dark the clouds are
  int rain;      // number of rain drops
  int snow;      // number of snow flakes
  bool storm;    // lightning
  bool fog;
};

// WMO weather code -> recipe. -1 (no weather known, or the weather display is off) shows a clear sky.
inline Weather weather_of(int code) {
  if (code <= 0) return {0, 0.0f, 0.0f, 0, 0, false, false};            // clear
  if (code <= 2) return {3, 0.35f, 0.0f, 0, 0, false, false};           // partly cloudy
  if (code == 3) return {5, 0.75f, 0.5f, 0, 0, false, false};           // overcast
  if (code <= 48) return {0, 0.55f, 0.2f, 0, 0, false, true};           // fog
  if (code <= 57) return {5, 0.80f, 0.6f, 14, 0, false, false};         // drizzle
  if (code <= 67) return {5, 0.90f, 0.75f, 26, 0, false, false};        // rain
  if (code <= 77) return {5, 0.85f, 0.45f, 0, 24, false, false};        // snow
  if (code <= 82) return {5, 0.90f, 0.8f, 32, 0, false, false};         // showers
  if (code <= 86) return {5, 0.85f, 0.5f, 0, 32, false, false};         // snow showers
  return {5, 1.0f, 0.95f, 32, 0, true, false};                          // thunderstorm
}

static Weather wx = {0, 0.0f, 0.0f, 0, 0, false, false};
static int wx_code = -2;               // code applied last; -2 = nothing applied yet
static float sky_dark = 0.0f;          // 0 = day, 1 = night; set by update()
static lv_obj_t *cloud_box[MAX_CLOUDS], *cloud_part[MAX_CLOUDS][3];
static const int FOG_LAYERS = 6;   // two drifting banks of three stacked layers each
static lv_obj_t *drop[MAX_DROPS], *fog_band[FOG_LAYERS], *flash;
static bool clouds_made = false, drops_made = false, fog_made = false;
static int drop_x[MAX_DROPS];
// Width, row and crossing time (ms) of each cloud
struct CloudRun {
  int w, y;
  uint32_t dur;
};
static CloudRun cloud_run[MAX_CLOUDS];
static uint32_t next_flash = 0;
// Last colours applied to clouds, fog and drops, so styles are only touched on a change
static uint32_t cc_cloud = 0xFFFFFFFF, cc_fog = 0xFFFFFFFF, cc_rain = 0xFFFFFFFF, cc_snow = 0xFFFFFFFF;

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
  // Clouds, rain, fog and birds move partly outside the screen. That would make the page scrollable,
  // and a swipe on the standby scene would drag it around, so scrolling is switched off.
  lv_obj_set_scrollable(lv_obj_get_parent(mountains), false);
  lv_obj_set_scrollable(sky_layer, false);
  lv_obj_set_scrollable(mountains, false);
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


// ---------------------------------------------------------------------------------------------
// Weather objects and animations
// ---------------------------------------------------------------------------------------------
// True while the object's page is on screen; the animations skip their work otherwise
inline bool on_screen(lv_obj_t *obj) { return lv_obj_get_screen(obj) == lv_screen_active(); }

// A plain box that ignores touch and scrolling (cloud part, rain drop, fog band, flash)
inline lv_obj_t *box(lv_obj_t *parent, int w, int h, int radius) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_clickable(o, false);
  lv_obj_set_scrollable(o, false);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  return o;
}

// Puts an object just above the mountains: in front of them, behind the birds and the clock chip
inline void above_mountains(lv_obj_t *obj, lv_obj_t *mountains) {
  lv_obj_move_to_index(obj, lv_obj_get_index(mountains) + 1);
}

// --- Clouds: three overlapping rounded shapes (a flat body and two puffs), drifting to the right ---
inline void make_clouds(lv_obj_t *sky_layer) {
  for (int i = 0; i < MAX_CLOUDS; i++) {
    cloud_box[i] = box(sky_layer, 10, 10, 0);
    lv_obj_set_style_bg_opa(cloud_box[i], LV_OPA_TRANSP, 0);
    for (int p = 0; p < 3; p++) cloud_part[i][p] = box(cloud_box[i], 10, 10, LV_RADIUS_CIRCLE);
    lv_obj_set_hidden(cloud_box[i], true);
  }
  clouds_made = true;
}

// Sizes the parts of cloud i from its width
inline void cloud_layout(int i) {
  const int w = cloud_run[i].w, h = w * 36 / 100;
  lv_obj_set_size(cloud_box[i], w, h);
  lv_obj_set_y(cloud_box[i], cloud_run[i].y);
  lv_obj_set_pos(cloud_part[i][0], 0, h * 45 / 100);
  lv_obj_set_size(cloud_part[i][0], w, h - h * 45 / 100);
  lv_obj_set_pos(cloud_part[i][1], w * 18 / 100, h * 12 / 100);
  lv_obj_set_size(cloud_part[i][1], h * 80 / 100, h * 80 / 100);
  lv_obj_set_pos(cloud_part[i][2], w * 42 / 100, 0);
  lv_obj_set_size(cloud_part[i][2], h, h);
}

inline void cloud_cb(void *var, int32_t v) {
  lv_obj_t *o = static_cast<lv_obj_t *>(var);
  if (on_screen(o)) lv_obj_set_x(o, v);
}

inline void cloud_start(int i, bool first);

// A cloud that has left on the right comes back on the left
inline void cloud_done(lv_anim_t *a) {
  for (int i = 0; i < MAX_CLOUDS; i++) {
    if (cloud_box[i] == a->var) {
      cloud_start(i, false);
      return;
    }
  }
}

// Starts the drift of cloud i. At first the clouds are spread over the sky; later each one enters at the left.
inline void cloud_start(int i, bool first) {
  const int w = cloud_run[i].w, end = 324;
  int from = -w;
  uint32_t dur = cloud_run[i].dur;
  if (first) {
    from = (int) lv_rand(-w, 300);
    dur = dur * (uint32_t) (end - from) / (uint32_t) (end + w);
  }
  lv_obj_set_x(cloud_box[i], from);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, cloud_box[i]);
  lv_anim_set_values(&a, from, end);
  lv_anim_set_duration(&a, dur);
  lv_anim_set_exec_cb(&a, cloud_cb);
  lv_anim_set_completed_cb(&a, cloud_done);
  lv_anim_start(&a);
}

// --- Rain and snow: one pool of small boxes, restyled as drops or flakes ---
// v runs 0 -> 252 (screen height plus margin). Rain falls slanted, snow sways while it sinks.
inline void drop_cb(void *var, int32_t v) {
  lv_obj_t *o = static_cast<lv_obj_t *>(var);
  if (!on_screen(o)) return;
  for (int i = 0; i < MAX_DROPS; i++) {
    if (drop[i] != var) continue;
    if (wx.snow > 0) lv_obj_set_pos(o, drop_x[i] + (int) lroundf(7.0f * sinf(v / 24.0f + i)), v - 8);
    else lv_obj_set_pos(o, drop_x[i] + v / 5, v - 12);
    return;
  }
}

// --- Fog: two banks in front of the mountains, drifting slowly back and forth. Each bank is three stacked,
// translucent layers of different height, which fades the edges softly. ---
inline void fog_cb(void *var, int32_t v) {
  lv_obj_t *o = static_cast<lv_obj_t *>(var);
  if (on_screen(o)) lv_obj_set_x(o, v);
}

// --- Lightning: a white flash over the whole scene; t runs 0 -> 700 ms, two flashes, the second weaker ---
inline void flash_cb(void *var, int32_t t) {
  float a = 0.0f;
  if (t < 70) a = 190.0f * t / 70.0f;
  else if (t < 290) a = 190.0f * (290 - t) / 220.0f;
  else if (t >= 330 && t < 400) a = 120.0f * (t - 330) / 70.0f;
  else if (t >= 400 && t < 620) a = 120.0f * (620 - t) / 220.0f;
  lv_obj_set_style_bg_opa(static_cast<lv_obj_t *>(var), (lv_opa_t) lroundf(a), 0);
}

inline void lightning() {
  if (flash == nullptr) return;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, flash);
  lv_anim_set_values(&a, 0, 700);
  lv_anim_set_duration(&a, 700);
  lv_anim_set_exec_cb(&a, flash_cb);
  lv_anim_start(&a);
}

// Colours of the weather objects for the current time of day. Only touches a style when the colour changed.
inline void tint() {
  const uint32_t cloud = mix(mix(0xF2F5F9, 0x8A93A1, wx.dark), 0x1E2636, sky_dark * 0.85f);
  if (clouds_made && cloud != cc_cloud) {
    for (int i = 0; i < MAX_CLOUDS; i++)
      for (int p = 0; p < 3; p++) lv_obj_set_style_bg_color(cloud_part[i][p], lv_color_hex(cloud), 0);
    cc_cloud = cloud;
  }
  const uint32_t fog = mix(0xD5DBE2, 0x3A4457, sky_dark);
  if (fog_made && fog != cc_fog) {
    for (int b = 0; b < FOG_LAYERS; b++) lv_obj_set_style_bg_color(fog_band[b], lv_color_hex(fog), 0);
    cc_fog = fog;
  }
  const uint32_t rain = mix(0xB9CDE8, 0x56688A, sky_dark), snow = mix(0xFFFFFF, 0x8F9BB5, sky_dark);
  const uint32_t drop_col = wx.snow > 0 ? snow : rain;
  if (drops_made && (wx.snow > 0 ? drop_col != cc_snow : drop_col != cc_rain)) {
    for (int i = 0; i < MAX_DROPS; i++) lv_obj_set_style_bg_color(drop[i], lv_color_hex(drop_col), 0);
    if (wx.snow > 0) cc_snow = drop_col;
    else cc_rain = drop_col;
  }
}

// Builds and starts what the weather code asks for, and stops everything else. Called when the code changes.
inline void apply_weather(int code, lv_obj_t *sky_layer, lv_obj_t *mountains) {
  lv_obj_t *page = lv_obj_get_parent(mountains);
  wx = weather_of(code);
  wx_code = code;
  // Force new colours, the kind of weather may have changed
  cc_cloud = cc_fog = cc_rain = cc_snow = 0xFFFFFFFF;

  // Clouds: width and row of each, in drawing order
  static const int WIDTH[MAX_CLOUDS] = {104, 76, 96, 68, 120};
  static const int ROW[MAX_CLOUDS] = {16, 40, 60, 28, 72};
  if (wx.clouds > 0 && !clouds_made) make_clouds(sky_layer);
  if (clouds_made) {
    for (int i = 0; i < MAX_CLOUDS; i++) {
      lv_anim_delete(cloud_box[i], nullptr);
      if (i < wx.clouds) {
        cloud_run[i] = {WIDTH[i], ROW[i], lv_rand(70000, 130000)};
        cloud_layout(i);
        lv_obj_set_hidden(cloud_box[i], false);
        cloud_start(i, true);
      } else {
        lv_obj_set_hidden(cloud_box[i], true);
      }
    }
  }

  // Rain or snow
  const int count = wx.rain + wx.snow;
  if (count > 0 && !drops_made) {
    for (int i = 0; i < MAX_DROPS; i++) {
      drop[i] = box(page, 1, 8, 0);
      above_mountains(drop[i], mountains);
      lv_obj_set_hidden(drop[i], true);
    }
    drops_made = true;
  }
  if (drops_made) {
    for (int i = 0; i < MAX_DROPS; i++) {
      lv_anim_delete(drop[i], nullptr);
      if (i >= count) {
        lv_obj_set_hidden(drop[i], true);
        continue;
      }
      uint32_t dur;
      if (wx.snow > 0) {
        const int d = i % 3 == 0 ? 3 : 2;
        lv_obj_set_size(drop[i], d, d);
        lv_obj_set_style_radius(drop[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(drop[i], 230, 0);
        drop_x[i] = (int) lv_rand(4, 312);
        dur = lv_rand(5000, 9000);
      } else {
        lv_obj_set_size(drop[i], 1, wx.rain > 20 ? 10 : 7);
        lv_obj_set_style_radius(drop[i], 0, 0);
        lv_obj_set_style_bg_opa(drop[i], 170, 0);
        drop_x[i] = (int) lv_rand(0, 360) - 50;
        dur = wx.rain > 20 ? lv_rand(380, 560) : lv_rand(520, 760);
      }
      lv_obj_set_pos(drop[i], drop_x[i], -20);
      lv_obj_set_hidden(drop[i], false);
      lv_anim_t a;
      lv_anim_init(&a);
      lv_anim_set_var(&a, drop[i]);
      lv_anim_set_values(&a, 0, 252);
      lv_anim_set_duration(&a, dur);
      lv_anim_set_delay(&a, lv_rand(0, dur));
      lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
      lv_anim_set_exec_cb(&a, drop_cb);
      lv_anim_start(&a);
    }
  }

  // Fog
  if (wx.fog && !fog_made) {
    // Centre row and layer heights of the two banks
    static const int CENTER[2] = {135, 188};
    static const int HEIGHT[3] = {96, 68, 40};
    for (int b = 0; b < FOG_LAYERS; b++) {
      const int bank = b / 3, h = HEIGHT[b % 3] - bank * 8;
      fog_band[b] = box(page, 480, h, h / 2);
      lv_obj_set_pos(fog_band[b], bank == 0 ? -80 : -40, CENTER[bank] - h / 2);
      lv_obj_set_style_bg_opa(fog_band[b], 28, 0);
      above_mountains(fog_band[b], mountains);
    }
    fog_made = true;
  }
  if (fog_made) {
    for (int b = 0; b < FOG_LAYERS; b++) {
      const int bank = b / 3;
      lv_anim_delete(fog_band[b], nullptr);
      lv_obj_set_hidden(fog_band[b], !wx.fog);
      if (!wx.fog) continue;
      lv_anim_t a;
      lv_anim_init(&a);
      lv_anim_set_var(&a, fog_band[b]);
      lv_anim_set_values(&a, bank == 0 ? -80 : -40, bank == 0 ? 0 : -90);
      lv_anim_set_duration(&a, bank == 0 ? 17000 : 23000);
      lv_anim_set_playback_duration(&a, bank == 0 ? 17000 : 23000);
      lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
      lv_anim_set_exec_cb(&a, fog_cb);
      lv_anim_start(&a);
    }
  }

  // Lightning
  if (wx.storm && flash == nullptr) {
    flash = box(page, 320, 240, 0);
    lv_obj_set_pos(flash, 0, 0);
    lv_obj_set_style_bg_color(flash, lv_color_hex(0xE6EEFF), 0);
    lv_obj_set_style_bg_opa(flash, LV_OPA_TRANSP, 0);
    above_mountains(flash, mountains);
  }
  next_flash = lv_tick_get() + lv_rand(3000, 8000);
  tint();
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
  // A closed sky takes the colour out of the sky and, with dark clouds, some of the light
  if (wx.cover > 0.0f) {
    top = mix(desat(top, 0.6f * wx.cover), 0x10141C, 0.3f * wx.dark);
    bottom = mix(desat(bottom, 0.6f * wx.cover), 0x10141C, 0.3f * wx.dark);
  }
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
  sky_dark = dark;
  const float twilight = fminf(fmaxf(1.0f - fabsf(s.elev - 2.0f) / 12.0f, 0.0f), 1.0f);
  static const uint32_t DAY[3] = {0x44596C, 0x2D3C46, 0x192129};
  static const uint32_t NIGHT[3] = {0x1B2438, 0x121A29, 0x090D18};
  static const float HAZE[3] = {0.40f, 0.22f, 0.08f};
  bool changed = false;
  for (int k = 0; k < 3; k++) {
    // Fog and rain wash the ridges out as well, the far ones most
    const float wet = wx.fog ? 1.0f : 0.5f * wx.cover;
    const uint32_t c = mix(mix(DAY[k], NIGHT[k], dark), bottom, fminf(0.9f, HAZE[k] * (twilight + 2.0f * wet)));
    if (c != mt_col[k]) {
      mt_col[k] = c;
      changed = true;
    }
  }
  if (changed) lv_obj_invalidate(mountains);

  // Stars come out with the dusk
  star_level = fminf(fmaxf((-s.elev - 3.0f) / 9.0f, 0.0f), 1.0f) * (1.0f - 0.9f * wx.cover);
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
    // Behind a closed sky the sun is gone
    const bool shown = wx.cover < 0.85f;
    lv_obj_set_style_bg_opa(sun, (lv_opa_t) lroundf(255.0f * (1.0f - 0.9f * wx.cover)), 0);
    lv_obj_set_style_bg_opa(glow, (lv_opa_t) lroundf(28.0f * (1.0f - wx.cover)), 0);
    lv_obj_set_hidden(sun, !shown);
    lv_obj_set_hidden(glow, !shown);
    lv_obj_set_hidden(moon, true);
  } else {
    // The moon takes the same path over the night, from sunset to the next sunrise
    const float night_len = 1440.0f - fmaxf(day_len, 0.0f);
    float since = minute - s.set;
    if (since < 0) since += 1440.0f;
    const float f = fminf(fmaxf(since / night_len, 0.0f), 1.0f);
    // Fixed arc height for the moon
    place(moon, MOON_D, f, 0.85f);
    lv_obj_set_hidden(moon, wx.cover >= 0.75f);
    lv_obj_set_hidden(sun, true);
    lv_obj_set_hidden(glow, true);
  }
  // Weather objects follow the time of day
  tint();
}

// Called twice a second while the standby page is showing
// weather is the WMO weather code, -1 if unknown (the scene then shows a clear sky).
inline void tick(lv_obj_t *page, lv_obj_t *sky_layer, lv_obj_t *const *birds, lv_obj_t *mountains, float lat,
                 float lon, int doy, float minute, int tz_min, int weather, bool force) {
  // First call after boot: create the objects
  if (!ready) {
    init(sky_layer, birds, mountains);
    force = true;
  }
#ifdef USE_HOST
  // Desktop simulation: SCENE_MIN=<minute of the day> freezes the time, SCENE_BIRD=1 sends a bird at once
  if (const char *e = getenv("SCENE_MIN")) minute = (float) atof(e);
  if (const char *e = getenv("SCENE_WX")) weather = atoi(e);
  static bool bird_sent = false;
  if (!bird_sent && getenv("SCENE_BIRD")) {
    bird_sent = true;
    fly();
  }
#endif
  // A new weather code rebuilds the weather objects and refreshes the sky right away
  if (weather != wx_code) {
    apply_weather(weather, sky_layer, mountains);
    force = true;
  }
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
  // Lightning every 5 to 18 s in a thunderstorm
  if (wx.storm && now >= next_flash) {
    lightning();
    next_flash = now + lv_rand(5000, 18000);
  }
  // By day a flock appears after a random pause of 10 seconds to 7 minutes; none in rain, snow, fog or storm
  if (sun_elev > 1.0f && wx.rain == 0 && wx.snow == 0 && !wx.fog && !wx.storm) {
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