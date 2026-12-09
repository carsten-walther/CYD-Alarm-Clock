#pragma once
// Standby scene: sky that follows the real sun, sun and moon crossing behind the mountains,
// twinkling stars at night and the odd bird by day. Only LVGL calls, no ESPHome types.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include "lvgl.h"

namespace scene {

static const int STARS = 18;
static const int BIRDS = 7;   // largest flock
static const float HORIZON = 195.0f;   // centre line below which sun and moon are hidden by the mountains
static const float TOP = 42.0f;        // highest centre of the arc
static const int SUN_D = 40;
static const int GLOW_D = 66;
static const int MOON_D = 30;

struct Sky {
  float elev;       // sun elevation in degrees
  float rise, set;  // local minutes of the day; rise == set means no sun today
  float noon_elev;  // highest elevation today
  bool polar_day;
};

// Simplified NOAA solar position; good to a minute or two, which is plenty here
inline Sky sun_state(float lat, float lon, int doy, float minute, int tz_min) {
  const double rad = M_PI / 180.0;
  const double g = 2.0 * M_PI / 365.0 * (doy - 1 + (minute / 60.0 - 12.0) / 24.0);
  const double eq = 229.18 * (0.000075 + 0.001868 * cos(g) - 0.032077 * sin(g) - 0.014615 * cos(2 * g) -
                              0.040849 * sin(2 * g));
  const double decl = 0.006918 - 0.399912 * cos(g) + 0.070257 * sin(g) - 0.006758 * cos(2 * g) +
                      0.000907 * sin(2 * g) - 0.002697 * cos(3 * g) + 0.00148 * sin(3 * g);
  const double latr = lat * rad;
  const double tst = minute + eq + 4.0 * lon - tz_min;   // true solar time in minutes
  const double ha = (tst / 4.0 - 180.0) * rad;
  Sky s{};
  s.elev = asin(sin(latr) * sin(decl) + cos(latr) * cos(decl) * cos(ha)) / rad;
  s.noon_elev = 90.0f - fabsf(lat - (float) (decl / rad));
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

inline uint32_t mix(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0;
  for (int shift = 16; shift >= 0; shift -= 8) {
    const float ca = (a >> shift) & 0xFF, cb = (b >> shift) & 0xFF;
    out |= (uint32_t) lroundf(ca + (cb - ca) * t) << shift;
  }
  return out;
}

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
static bool ready = false;
static lv_obj_t *glow, *sun, *moon, *star[STARS], *bird[BIRDS];
static int star_dim[STARS];      // 0..100, how far a twinkle has dimmed the star
static float star_level = 0.0f;  // 0..1, how much night there is
static uint32_t last_update = 0, next_twinkle = 0, next_bird = 0;
static uint32_t last_top = 0xFFFFFFFF, last_bottom = 0xFFFFFFFF;
static float sun_elev = -30.0f;

struct Flight {
  int dir;
  int base_y;
  int phase;
  float amp;    // height of the up and down wobble
  float wave;   // length of the wobble
};
static Flight flight[BIRDS];

static const lv_point_precise_t WINGS_DOWN[] = {{0, 1}, {6, 6}, {12, 1}};
static const lv_point_precise_t WINGS_UP[] = {{0, 6}, {6, 3}, {12, 6}};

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

inline void init(lv_obj_t *sky_layer, lv_obj_t *const *birds) {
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
  glow = disc(sky_layer, GLOW_D, 0xFFB45A, 28);
  sun = disc(sky_layer, SUN_D, 0xFFD27A, 255);
  moon = disc(sky_layer, MOON_D, 0xE9EDF7, 255);
  lv_obj_t *crater = disc(moon, 7, 0xC9CFE0, 255);
  lv_obj_set_pos(crater, 7, 6);
  crater = disc(moon, 5, 0xC9CFE0, 255);
  lv_obj_set_pos(crater, 17, 15);
  crater = disc(moon, 4, 0xC9CFE0, 255);
  lv_obj_set_pos(crater, 8, 18);
  lv_obj_set_hidden(glow, true);
  lv_obj_set_hidden(sun, true);
  lv_obj_set_hidden(moon, true);

  for (int i = 0; i < BIRDS; i++) {
    lv_obj_set_hidden(bird[i], true);
    lv_line_set_points(bird[i], WINGS_DOWN, 3);
  }
  ready = true;
}

inline void apply_star(int i) {
  const float dim = 1.0f - 0.85f * star_dim[i] / 100.0f;
  lv_obj_set_style_bg_opa(star[i], (lv_opa_t) lroundf(255.0f * star_level * dim), 0);
}

inline void twinkle_cb(void *var, int32_t v) {
  for (int i = 0; i < STARS; i++) {
    if (star[i] == var) {
      star_dim[i] = v <= 100 ? v : 200 - v;   // 0 -> 100 -> 0
      apply_star(i);
      return;
    }
  }
}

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

// Path of sun or moon: from the left edge up and over to the right edge, behind the mountains at both ends
inline void place(lv_obj_t *obj, int d, float f, float height) {
  const float x = -12.0f + f * 344.0f;
  const float y = HORIZON - height * (HORIZON - TOP) * sinf((float) M_PI * f);
  lv_obj_set_pos(obj, (int) lroundf(x - d / 2.0f), (int) lroundf(y - d / 2.0f));
}

inline void update(lv_obj_t *page, lv_obj_t *mountains, float lat, float lon, int doy, float minute, int tz_min) {
  const Sky s = sun_state(lat, lon, doy, minute, tz_min);
  sun_elev = s.elev;

  // Sky
  uint32_t top, bottom;
  sky_colors(s.elev, &top, &bottom);
  if (top != last_top || bottom != last_bottom) {
    lv_obj_set_style_bg_color(page, lv_color_hex(top), 0);
    lv_obj_set_style_bg_grad_color(page, lv_color_hex(bottom), 0);
    lv_obj_set_style_bg_grad_dir(page, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    last_top = top;
    last_bottom = bottom;
  }

  // The mountains turn dark blue with the night
  const float dark = fminf(fmaxf((6.0f - s.elev) / 18.0f, 0.0f), 1.0f);
  lv_obj_set_style_image_recolor(mountains, lv_color_hex(mix(0x2A1E3A, 0x050914, dark)), 0);
  lv_obj_set_style_image_recolor_opa(mountains, (lv_opa_t) lroundf(dark * 150.0f), 0);

  // Stars come out with the dusk
  star_level = fminf(fmaxf((-s.elev - 3.0f) / 9.0f, 0.0f), 1.0f);
  for (int i = 0; i < STARS; i++) apply_star(i);

  // Sun by day, moon by night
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
    const float night_len = 1440.0f - fmaxf(day_len, 0.0f);
    float since = minute - s.set;
    if (since < 0) since += 1440.0f;
    const float f = fminf(fmaxf(since / night_len, 0.0f), 1.0f);
    place(moon, MOON_D, f, 0.85f);
    lv_obj_set_hidden(moon, false);
    lv_obj_set_hidden(sun, true);
    lv_obj_set_hidden(glow, true);
  }
}

// Called twice a second while the standby page is showing
inline void tick(lv_obj_t *page, lv_obj_t *sky_layer, lv_obj_t *const *birds, lv_obj_t *mountains, float lat,
                 float lon, int doy, float minute, int tz_min, bool force) {
  if (!ready) {
    init(sky_layer, birds);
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
  const uint32_t now = lv_tick_get();
  if (force || now - last_update >= 10000) {
    update(page, mountains, lat, lon, doy, minute, tz_min);
    last_update = now;
  }
  if (star_level > 0.05f && now >= next_twinkle) {
    twinkle();
    next_twinkle = now + lv_rand(500, 1600);
  }
  // By day a flock appears after a random pause of 10 seconds to 7 minutes
  if (sun_elev > 4.0f) {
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
