#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "dgx_bits.h"
#include "dgx_draw.h"
#include "dgx_ease.h"
#include "dgx_font.h"
#include "dgx_fonts.h"
#include "dgx_hw_font.h"
#include "dgx_lut.h"
#include "dgx_matrix_morph.h"
#include "dgx_morph.h"
#include "dgx_morph_render.h"
#include "dgx_morph_sources.h"
#include "dgx_vscreen.h"
#include "fonts/font0ss.h"
#include "sdkconfig.h"

#include "display.h"
#include "weather.h"
#include "weather_face.h"

static const char *TAG = "weather_face";

/* The weather becomes the next one in so long. */
#define MORPH_US 1000000LL
/* The pen is this many cells thick. */
#define PEN_CELLS 9.0f
/* The temperature is written by a pen as the name of the place is, and taken away twice as fast: cells of effort in a second. */
#define WRITE_TEMPO 1500.0f
#define ERASE_TEMPO 3000.0f
#define BEND_EFFORT 6.0f
/*
 * "℃" is one symbol as wide and as tall as a digit, made as in the CasusDotView
 * font: a small ring in its upper left corner, and a narrow C lower and to
 * the right. The shares are of the box of a digit. It stands at the right
 * edge of the place, so many cells after the number.
 */
#define DEGREE_SHARE   (3 / 7.0f)  /* the ring, of the width */
#define C_WIDTH_SHARE  (4 / 7.0f)
#define C_HEIGHT_SHARE (10 / 12.0f)
#define UNIT_GAP       12
/*
 * The number is right before it, every symbol in a place of its own that it
 * never leaves: the units, the tens or the minus of a number of one digit,
 * the minus of a number of two. So many cells are free between two places.
 */
#define PLACES    3
#define PLACE_GAP 16

#define INK 255
/* By night the weather is this bright against the day; the hue is not touched. It goes there in so many steps. */
#define NIGHT_LIGHT  0.6f
#define LIGHT_STEPS  64

/*
 * The symbols are those of the Weather Icons font by Erik Flowers, made by
 * dgx at build time with the symbols of the table of weather.c, as
 * main/CMakeLists.txt asks. Every pixel of a symbol is a dot, and all the
 * symbols have one box.
 *
 * The dots are drawn by the glow renderer of dgx. A font turned into dots
 * keeps the steps of its one-bit picture: every frame is blurred so many
 * times before it goes to the screen. One pass costs no memory since dgx
 * 0.4.9, where it is made row by row on the way to the screen; more passes
 * take a copy of the frame, a byte a pixel. 0: not blurred at all.
 */
static const int blur_passes = 1;

/*
 * A dot of the old symbol that the new one has no use for does not fade
 * where it is: it flies into the nearest dot that stays and goes out there,
 * not further than so many dots. A cloud that becomes smaller is thus drawn
 * in, not melted.
 */
static const dgx_morph_options_t morph_options = {.orphans = DGX_MORPH_ORPHANS_MERGE, .merge_radius = 8};

typedef struct {
    uint32_t symbol;
    int      temperature;
    int64_t  at; /* the moment it is for, in seconds of the epoch; 0: not known */
} shown_t;

#if CONFIG_CLOCK_FORECAST
/* A moment of the forecast is shown so long after the last step; then the weather of now comes back. */
#define FORECAST_SHOWN_US (60 * 1000000LL)
/*
 * The time the weather is for stands behind the symbol, in the dots of the
 * CasusDotView font of dgx, as large as the dots of the symbol, in the color
 * of the clock and this dim: it can be read, but the symbol matters more.
 * Its dots fly by their order in the font: dot i of a digit to dot i of the
 * next one.
 */
#define TIME_LIGHT 0.45f
#define TIME_GLYPHS 5 /* "HH:MM" */
#endif

typedef struct {
    uint8_t r, g, b;
} rgb_t;

static weather_face_config_t cfg;
static QueueHandle_t         queue;

/* the symbol */
static dgx_font_t       *symbols;
static dgx_morph_glow_t *glow;
static dgx_bit_matrix_t *matrix; /* of the symbol shown */
static int               cell, glow_radius;
static int               symbol_x, symbol_y;
static int               symbol_dx; /* where the dots of the symbol start in their frame */

/* the temperature: a frame is drawn in a band, 8 bits a pixel, and sent to the screen whole */
static dgx_font_t   *font;
static dgx_screen_t *band;
static SemaphoreHandle_t band_hold, glow_hold; /* of the band and of the frame of dots: taken to draw into them */
static int           band_x, band_y;
static int           base_y;
static float         scale_x, scale_y;
static int           pen;
static dgx_hw_context_t hw;               /* how the number is written: into the band, at its size, by the pen */
static int           digits_top;          /* of the digits, in cells of the font */
static int           degree_r;            /* of the ring, in pixels */
static int           unit_x;              /* of the box of "℃" in the band */
static int           digit_width;         /* of the widest digit, in cells */
static int           c_left;              /* of the letter C of the font, in cells */
static float         c_scale_x, c_scale_y;
static int           c_y;                 /* of its base line in the band */
static float         pitch;               /* of the places, in cells */
static struct {
    int  x;     /* of the place in the band */
    char shown; /* the symbol written there; 0: nothing */
} places[PLACES];
static rgb_t         color;
static bool          has_weather;
static int           light = LIGHT_STEPS;           /* how bright what is shown is, of LIGHT_STEPS */
static portMUX_TYPE  asked_lock = portMUX_INITIALIZER_UNLOCKED;
static shown_t       asked;                         /* the weather asked for last, under the lock */
static bool          has_asked;
static float         night_wanted;                  /* 0: day .. 1: night, under the lock */
#if CONFIG_CLOCK_FORECAST
/* under the lock: the weather of now, the forecast after it and which of them is shown, 0: now */
static shown_t       now_shown;
static weather_point_t forecast[WEATHER_FORECAST_POINTS];
static int           forecast_count;
static int           step_shown;
static int64_t       back_us;                       /* when the weather of now comes back */

/* the time behind the symbol: a glow of its own as large as the frame of dots, its frames copied into a map taken with it */
static dgx_font_t   *time_font;
static dgx_morph_glow_t *time_glow;
static uint8_t      *time_map;
static int           time_x[TIME_GLYPHS], time_base;
static char          time_shown[TIME_GLYPHS + 1];   /* "" before the first */
static dgx_font_symbol_morph_t *time_morphs[TIME_GLYPHS];
static int           glow_w, glow_h;
#endif

/* A color as bright as the hour lets it be: all three parts by one share, so the hue stays. */
static rgb_t lit(rgb_t c)
{
    rgb_t dim = {(uint8_t)(c.r * light / LIGHT_STEPS), (uint8_t)(c.g * light / LIGHT_STEPS), (uint8_t)(c.b * light / LIGHT_STEPS)};
    return dim;
}

static rgb_t mix(rgb_t a, rgb_t b, float t)
{
    rgb_t c = {(uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t)};
    return c;
}

/* The largest dots with which the box of a symbol and the glow around it fit the place. */
static bool symbol_layout(int x, int width)
{
    symbols = weather_icons();
    matrix = dgx_morph_glyph_matrix(symbols, 0); /* no such symbol: an empty box */
    if (!matrix) return false;
    int most = width / matrix->width < cfg.height / matrix->height ? width / matrix->width : cfg.height / matrix->height;
    for (cell = most; cell > 0; --cell) {
        /* the radius the glow renderer gives its discs */
        glow_radius = cell / 2 + cell / 4 > 2 ? cell / 2 + cell / 4 : 2;
        int w = matrix->width * cell + 2 * glow_radius, h = matrix->height * cell + 2 * glow_radius;
        if (w > width || h > cfg.height) continue;
#if CONFIG_CLOCK_FORECAST
        /* the frame of dots is the whole place: the symbol at its right, the time at its left, under the symbol as little as may be */
        int frame_w = width;
        glow_w = width;
        glow_h = h;
#else
        int frame_w = w;
#endif
        symbol_dx = frame_w - w + glow_radius;
        symbol_x = x + (width - frame_w) / 2;
        glow = dgx_morph_glow_create(frame_w, h, cell, cfg.screen->color_bits);
        if (!glow) continue;
        if (blur_passes > 0 && !dgx_morph_glow_set_filter(glow, dgx_morph_glow_blur, (void *)&blur_passes)) {
            ESP_LOGW(TAG, "No memory to blur the symbol");
        }
        symbol_y = cfg.y + (cfg.height - h) / 2;
        ESP_LOGI(TAG, "Symbol: box %dx%d dots, a dot %d pixels, %dx%d at %d,%d", matrix->width, matrix->height, cell, w, h, symbol_x,
                 symbol_y);
        return true;
    }
    return false;
}

#if CONFIG_CLOCK_FORECAST
/*
 * The time behind the symbol: "HH:MM" in the middle of the frame of dots, a
 * dot of the font as large as a dot of the symbol. Its dots go into a glow of
 * their own, so they are discs as those of the symbol and glow after as they
 * do; the glow shows nothing, its filter keeps every frame in time_map.
 */
static void time_keep(void *user_data, uint8_t *brightness, int width, int height)
{
    (void)user_data;
    memcpy(time_map, brightness, (size_t)width * height);
}

static bool time_layout(void)
{
    time_font = dgx_font_forecast_time();
    time_map = heap_caps_calloc(1, (size_t)glow_w * glow_h, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    time_glow = dgx_morph_glow_create(glow_w, glow_h, cell, cfg.screen->color_bits);
    if (!time_map || !time_glow || !dgx_morph_glow_set_filter(time_glow, time_keep, NULL)) return false;
    /* a dot of the font is a dot of the symbol: measured in pixels */
    dgx_font_context_t measure = {.font = time_font, .scale = cell};
    int                top, height;
    int                width = dgx_font_bounds(&measure, "00:00", &top, &height);
    int                x = glow_radius;
    char               prefix[TIME_GLYPHS + 1] = "00:00";
    for (int i = 0; i < TIME_GLYPHS; ++i) {
        prefix[i] = 0;
        time_x[i] = x + dgx_font_bounds(&measure, prefix, NULL, NULL);
        prefix[i] = "00:00"[i];
    }
    /* higher than the middle: a third of the room above it, two thirds below */
    time_base = (glow_h - height) / 3 - top;
    ESP_LOGI(TAG, "Time behind the symbol: %dx%d pixels, dots of %d, at %d,%d of the frame", width, height, cell, x, time_base);
    return true;
}

/* The time as far as t on its way from the one shown to the next one, into time_map. */
static void time_draw(float t)
{
    float eased = dgx_morph_ease(DGX_MORPH_SMOOTHSTEP, t);
    for (int g = 0; g < TIME_GLYPHS; ++g) dgx_morph_symbol_draw(time_morphs[g], eased, dgx_morph_glow_dot, time_glow);
    dgx_morph_glow_present(time_glow, t, NULL, 0, 0);
}

/*
 * The frame of dots right before it goes to the screen: blurred as before,
 * then the time put under the symbol. The table of colors has two halves:
 * below 128 the time in the color of the clock, from 128 on the symbol in
 * the color of the temperature. Where the symbol is brighter than the time
 * shows, the symbol is there.
 */
static void time_under_symbol(void *user_data, uint8_t *brightness, int width, int height)
{
    (void)user_data;
    dgx_morph_glow_blur((void *)&blur_passes, brightness, width, height);
    const int light = (int)lroundf(TIME_LIGHT * 256);
    for (int i = 0; i < width * height; ++i) {
        int symbol = brightness[i], time = time_map[i];
        brightness[i] = (uint8_t)(symbol * 256 >= time * light ? 128 + symbol / 2 : time / 2);
    }
}

/* "HH:MM" of a moment, local time; "" for none. */
static void time_text(int64_t at, char *text)
{
    text[0] = 0;
    if (!at) return;
    time_t    when = (time_t)at;
    struct tm tm;
    localtime_r(&when, &tm);
    snprintf(text, TIME_GLYPHS + 1, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

/* The way of every glyph of the time from the one shown to the next one; false when it stays as it is. */
static bool time_plan(int64_t at)
{
    char next[TIME_GLYPHS + 1];
    time_text(at, next);
    bool changes = strcmp(next, time_shown) != 0;
    for (int g = 0; g < TIME_GLYPHS; ++g) {
        uint32_t from = time_shown[0] ? (uint8_t)time_shown[g] : ' ', to = next[0] ? (uint8_t)next[g] : ' ';
        time_morphs[g] = dgx_font_morph_create(time_font, from, to, time_x[g], time_base, time_x[g], time_base, cell);
    }
    strcpy(time_shown, next);
    return changes;
}

static void time_plan_done(void)
{
    for (int g = 0; g < TIME_GLYPHS; ++g) {
        if (time_morphs[g]) dgx_font_morph_destroy(&time_morphs[g]);
    }
}

/* The color of the time behind the symbol: the one of the clock at this hour, dimmed. */
static rgb_t time_color(float night)
{
    float r = ((cfg.time_ink >> 16) & 0xff) * (1 - night) + ((cfg.time_ink_night >> 16) & 0xff) * night;
    float g = ((cfg.time_ink >> 8) & 0xff) * (1 - night) + ((cfg.time_ink_night >> 8) & 0xff) * night;
    float b = (cfg.time_ink & 0xff) * (1 - night) + (cfg.time_ink_night & 0xff) * night;
    rgb_t c = {(uint8_t)lroundf(r * TIME_LIGHT), (uint8_t)lroundf(g * TIME_LIGHT), (uint8_t)lroundf(b * TIME_LIGHT)};
    return c;
}
#endif

/* A symbol of the number as text; the minus is the minus sign of the font, as high as the middle of a digit, not its hyphen. */
static const char *symbol_text(char symbol, char *text)
{
    if (symbol == '-') return "\xE2\x88\x92"; /* U+2212 */
    text[0] = symbol;
    text[1] = 0;
    return text;
}

/* What puts a symbol in the middle of a place, in cells. */
static float symbol_shift(char symbol)
{
    char one[2];
    int  left, top, right, bottom;
    if (!dgx_hw_text_box(font, symbol_text(symbol, one), &left, &top, &right, &bottom)) return 0;
    return (pitch - (right - left + 1)) / 2 - left;
}

/* Digits as tall as the place; as wide too, unless three places and "℃" need them narrower. */
static bool temperature_layout(int x, int width)
{
    int left, right, top, bottom, c_right, c_top, c_bottom;
    font = font0ss();
    if (!dgx_hw_text_box(font, "0123456789", &left, &top, &right, &bottom)) return false;
    int tall = bottom - top + 1;
    digits_top = top;
    for (int d = 0; d < 10; ++d) {
        char digit[2] = {(char)('0' + d), 0};
        if (!dgx_hw_text_box(font, digit, &left, &top, &right, &bottom)) return false;
        if (right - left + 1 > digit_width) digit_width = right - left + 1;
    }
    if (!dgx_hw_text_box(font, "C", &c_left, &c_top, &c_right, &c_bottom)) return false;
    pitch = digit_width + PLACE_GAP;
    pen = 1;
    for (int pass = 0; pass < 2; ++pass) {
        scale_y = (float)(cfg.height - 3 * pen) / tall;
        scale_x = (float)(width - 2 * pen) / (PLACES * pitch + UNIT_GAP + digit_width);
        if (scale_x > scale_y) scale_x = scale_y;
        if (!(scale_x > 0 && scale_y > 0)) return false;
        pen = (int)lroundf(scale_x * PEN_CELLS);
        if (pen < 1) pen = 1;
    }
    /* the ring is round: by the size across, and no thinner than its own line */
    degree_r = (int)lroundf(digit_width * DEGREE_SHARE * scale_x / 2);
    if (degree_r < pen + 1) degree_r = pen + 1;
    band = dgx_vscreen_init(width, cfg.height, 8, DgxScreenRGB);
    if (!band) return false;
    /* a batch that is never closed: the band keeps count of where it has been drawn into */
    dgx_screen_batch_begin(band);
    hw = (dgx_hw_context_t){
        .scr = band,
        .font = font,
        .scale_x = scale_x,
        .scale_y = scale_y,
        /* the edge of the pen is soft; with the paper for ink such a pen takes the ink off every pixel it touches */
        .width = DGX_PEN_SOFT | pen,
        .color = INK,
        .pace = dgx_hw_pace(font, BEND_EFFORT),
    };
    band_x = x;
    band_y = cfg.y;
    base_y = (int)lroundf((cfg.height - tall * scale_y) / 2 - digits_top * scale_y);
    unit_x = width - pen - (int)lroundf(digit_width * scale_x);
    for (int i = 0; i < PLACES; ++i) places[i].x = unit_x - (int)lroundf((UNIT_GAP + (PLACES - i) * pitch) * scale_x);
    /* the C of the font squeezed into its part of the box, its foot where the feet of the digits are */
    c_scale_x = scale_x * digit_width * C_WIDTH_SHARE / (c_right - c_left + 1);
    c_scale_y = scale_y * tall * C_HEIGHT_SHARE / (c_bottom - c_top + 1);
    c_y = base_y + (int)lroundf((digits_top + tall - 1) * scale_y - c_bottom * c_scale_y);
    ESP_LOGI(TAG, "Temperature: %.3f x %.3f pixels a cell, pen %d, band %dx%d at %d,%d", scale_x, scale_y, pen, band->width,
             band->height, band_x, band_y);
    return true;
}

/* "℃": the ring in the upper left corner of its box, the C in the rest of it */
static void draw_ring(void)
{
    int cx = unit_x + degree_r;
    int cy = base_y + (int)lroundf(digits_top * scale_y) + degree_r;
    /* two circles with the soft edge of the pen: the inner one, of the paper, covers the middle of the outer one */
    dgx_fill_circle(band, cx, cy, DGX_PEN_SOFT | degree_r, INK);
    if (degree_r > pen) dgx_fill_circle(band, cx, cy, DGX_PEN_SOFT | (degree_r - pen), 0);
}

static int c_x(void)
{
    return unit_x + (int)lroundf(digit_width * (1 - C_WIDTH_SHARE) * scale_x - c_left * c_scale_x);
}

/*
 * The band, held by the caller, goes to the screen in the color of the ink:
 * all of it when the ink is another, else only where it has been drawn into.
 */
static void band_present(rgb_t ink, bool whole)
{
    static uint16_t lut[256];
    ink = lit(ink);
    dgx_lut_gradient(lut, 0, 256, 0x000000, dgx_rgb_to_24(ink.r, ink.g, ink.b));
    if (whole) {
        display_show(band_hold, band, band_x, band_y, lut);
    } else {
        display_show_changed(band_hold, band, band_x, band_y, lut);
    }
}

/*
 * A text is written by a pen into the band, and the band goes to the screen
 * as the pen goes. Written with the paper, the pen takes away what it has
 * written before: the same way with the same thickness.
 */
static void write_in_band(const dgx_hw_context_t *how, int x, int y, const char *text, rgb_t ink)
{
    dgx_hw_writing_t writing;
    dgx_hw_writing_begin_with(&writing, how, x, y, text);
    int64_t start_us = esp_timer_get_time(), pace_us = 0;
    bool    finished;
    do {
        display_pace(&pace_us);
        display_take(band_hold);
        finished = dgx_hw_writing_draw_to(&writing, (how->color ? WRITE_TEMPO : ERASE_TEMPO) * (esp_timer_get_time() - start_us) * 1e-6f);
        band_present(ink, false);
        vTaskDelay(1);
    } while (!finished);
}

/* A symbol of the number in its place, written or taken away. */
static void write_symbol(int place, char symbol, uint32_t paint, rgb_t ink)
{
    char             one[2];
    dgx_hw_context_t how = hw;
    how.color = paint;
    write_in_band(&how, places[place].x + (int)lroundf(symbol_shift(symbol) * scale_x), base_y, symbol_text(symbol, one), ink);
}

static void symbol_frame(const dgx_morph_t *morph, float t, rgb_t ink)
{
    static uint32_t lut[256];
    display_take(glow_hold);
    ink = lit(ink);
#if CONFIG_CLOCK_FORECAST
    portENTER_CRITICAL(&asked_lock);
    float night = night_wanted;
    portEXIT_CRITICAL(&asked_lock);
    rgb_t clock = time_color(night);
    for (int i = 0; i < 128; ++i) lut[i] = dgx_screen_rgb(cfg.screen, clock.r * i / 127, clock.g * i / 127, clock.b * i / 127);
    for (int i = 0; i < 128; ++i) lut[128 + i] = dgx_screen_rgb(cfg.screen, ink.r * i / 127, ink.g * i / 127, ink.b * i / 127);
    time_draw(t);
#else
    for (int i = 0; i < 256; ++i) lut[i] = dgx_screen_rgb(cfg.screen, ink.r * i / 255, ink.g * i / 255, ink.b * i / 255);
#endif
    dgx_morph_glow_set_lut(glow, lut);
    dgx_morph_draw(morph, t, symbol_dx, glow_radius, cell, true, dgx_morph_glow_dot, glow);
    display_show_glow(glow_hold, glow, t, symbol_x, symbol_y);
}

/* The weather shown goes into another one. */
static void turn(const shown_t *next)
{
    rgb_t next_color;
    weather_temp_to_rgb(next->temperature, &next_color.r, &next_color.g, &next_color.b);
    if (!has_weather) color = next_color;

    /* another hour: what is written is shown as bright as it lets, before anything is written anew */
    portENTER_CRITICAL(&asked_lock);
    float night = night_wanted;
    portEXIT_CRITICAL(&asked_lock);
    int  level = (int)lroundf((1 - (1 - NIGHT_LIGHT) * night) * LIGHT_STEPS);
    bool relight = has_weather && level != light;
    light = level;
    if (relight) {
        display_take(band_hold);
        band_present(color, true);
    }

    /* the units at the right, the tens before them, the minus right before the number */
    int  degrees = next->temperature < -99 ? 99 : next->temperature > 99 ? 99 : abs(next->temperature);
    char symbols_next[PLACES] = {0, 0, (char)('0' + degrees % 10)};
    if (degrees > 9) symbols_next[1] = (char)('0' + degrees / 10);
    if (next->temperature < 0) symbols_next[degrees > 9 ? 0 : 1] = '-';
    if (!has_weather) {
        display_take(band_hold);
        dgx_fill_rectangle(band, 0, 0, band->width, band->height, 0);
        display_give(band_hold);
    }

    /* a symbol the font has not is an empty box: the dots gather in its middle and fade */
    dgx_bit_matrix_t *next_matrix = dgx_morph_glyph_matrix(symbols, next->symbol);
    bool              symbol_changes = next_matrix && !dgx_matrix_equals(matrix, next_matrix);
    dgx_morph_t      *symbol = next_matrix ? dgx_morph_create_with(matrix, next_matrix, dgx_morph_sources_cells, NULL, &morph_options) : NULL;
    if (!symbol) ESP_LOGE(TAG, "No memory for a morph");
#if CONFIG_CLOCK_FORECAST
    /* the time behind the symbol flows into the next one with it */
    bool time_changes = time_plan(next->at);
#else
    bool time_changes = false;
#endif

    /* what is written takes the color of the new temperature while the symbol becomes the next one */
    bool recolor = memcmp(&color, &next_color, sizeof(color)) != 0;
    /* a symbol that stays is drawn once more, as bright as the hour lets */
    if (relight && !symbol_changes && !recolor && !time_changes && symbol) symbol_frame(symbol, 1, color);
    if (symbol_changes || recolor || time_changes) {
        int64_t start_us = esp_timer_get_time(), now_us, symbol_us = 0, longest_us = 0, pace_us = 0;
        int     frames = 0;
        float   t;
        do {
            display_pace(&pace_us);
            now_us = esp_timer_get_time();
            t = dgx_morph_progress(start_us, now_us, MORPH_US);
            float eased = dgx_morph_ease(DGX_MORPH_SMOOTHSTEP, t);
            rgb_t ink = mix(color, next_color, eased);
            if (recolor) {
                display_take(band_hold);
                band_present(ink, true);
            }
            if (symbol) {
                /* drawn and sent; the wait for the frame before it to be shown is in this time as well */
                int64_t frame_us = esp_timer_get_time();
                symbol_frame(symbol, t, ink);
                frame_us = esp_timer_get_time() - frame_us;
                symbol_us += frame_us;
                if (frame_us > longest_us) longest_us = frame_us;
            }
            ++frames;
            vTaskDelay(1);
        } while (t < 1);
        if (symbol) {
            ESP_LOGI(TAG, "Symbol U+%04lx: %d frames in %lld ms, a frame takes %lld us, the longest one %lld us", (unsigned long)next->symbol, frames,
                     (esp_timer_get_time() - start_us) / 1000, symbol_us / frames, longest_us);
        }
    }

    dgx_morph_destroy(&symbol);
#if CONFIG_CLOCK_FORECAST
    time_plan_done();
#endif
    if (next_matrix) {
        dgx_matrix_destroy(&matrix);
        matrix = next_matrix;
    }
    color = next_color;

    /*
     * The temperature changes seldom, and it is always a pen that writes it,
     * after the symbol has become the next one: the symbols that change are
     * taken away by the pen the way they were written, then the new ones are
     * written. The first one is followed by "℃".
     */
    for (int i = 0; i < PLACES; ++i) {
        if (places[i].shown && places[i].shown != symbols_next[i]) write_symbol(i, places[i].shown, 0, color);
    }
    for (int i = 0; i < PLACES; ++i) {
        if (symbols_next[i] && places[i].shown != symbols_next[i]) write_symbol(i, symbols_next[i], INK, color);
        places[i].shown = symbols_next[i];
    }
    if (!has_weather) {
        display_take(band_hold);
        draw_ring();
        display_give(band_hold);
        /* the C of the font squeezed into its part of the box */
        dgx_hw_context_t how = hw;
        how.scale_x = c_scale_x;
        how.scale_y = c_scale_y;
        write_in_band(&how, c_x(), c_y, "C", color);
    }
    has_weather = true;
}

static void weather_face_task(void *arg)
{
    (void)arg;
    for (;;) {
        shown_t    next;
        TickType_t wait = portMAX_DELAY;
#if CONFIG_CLOCK_FORECAST
        /* a moment of the forecast is shown until it is time for the weather of now to come back */
        portENTER_CRITICAL(&asked_lock);
        bool    leafed = step_shown != 0;
        int64_t back = back_us;
        portEXIT_CRITICAL(&asked_lock);
        if (leafed) {
            int64_t left_us = back - esp_timer_get_time();
            wait = left_us > 0 ? pdMS_TO_TICKS(left_us / 1000) + 1 : 0;
        }
#endif
        if (xQueueReceive(queue, &next, wait) == pdTRUE) {
            turn(&next);
            continue;
        }
#if CONFIG_CLOCK_FORECAST
        portENTER_CRITICAL(&asked_lock);
        step_shown = 0;
        next = now_shown;
        asked = next;
        portEXIT_CRITICAL(&asked_lock);
        ESP_LOGI(TAG, "Back to the weather of now");
        turn(&next);
#endif
    }
}

void weather_face_show(const weather_point_t *now, const weather_point_t *points, int count)
{
    shown_t next = {.symbol = now->symbol, .temperature = now->temperature, .at = now->at};
    bool    leafed = false;
    portENTER_CRITICAL(&asked_lock);
#if CONFIG_CLOCK_FORECAST
    now_shown = next;
    forecast_count = count < WEATHER_FORECAST_POINTS ? count : WEATHER_FORECAST_POINTS;
    memcpy(forecast, points, sizeof(*points) * forecast_count);
    if (step_shown > forecast_count) step_shown = forecast_count;
    leafed = step_shown != 0;
#else
    (void)points;
    (void)count;
#endif
    if (!leafed) asked = next;
    has_asked = true;
    portEXIT_CRITICAL(&asked_lock);
    /* while the forecast is leafed through, the weather of now waits until it comes back */
    if (queue && !leafed) xQueueOverwrite(queue, &next);
}

void weather_face_step(int steps)
{
#if CONFIG_CLOCK_FORECAST
    int64_t now = (int64_t)time(NULL);
    portENTER_CRITICAL(&asked_lock);
    int step = step_shown + steps, way = steps > 0 ? 1 : -1;
    /* a moment already gone is passed over */
    while (step > 0 && step <= forecast_count && forecast[step - 1].at <= now) step += way;
    if (step > forecast_count) step = step_shown;
    if (step < 0) step = 0;
    bool    changes = step != step_shown && has_asked;
    shown_t next = step ? (shown_t){.symbol = forecast[step - 1].symbol, .temperature = forecast[step - 1].temperature, .at = forecast[step - 1].at}
                        : now_shown;
    if (changes) {
        step_shown = step;
        asked = next;
    }
    back_us = esp_timer_get_time() + FORECAST_SHOWN_US;
    portEXIT_CRITICAL(&asked_lock);
    if (changes) {
        ESP_LOGI(TAG, "Step %d of %d: %d C, U+%04lx", step, forecast_count, next.temperature, (unsigned long)next.symbol);
        if (queue) xQueueOverwrite(queue, &next);
    }
#else
    (void)steps;
#endif
}

void weather_face_symbol_box(int *x, int *y, int *width, int *height)
{
    /* the whole frame of dots: the symbol and the time beside it */
    *x = symbol_x;
    *y = symbol_y;
#if CONFIG_CLOCK_FORECAST
    *width = glow_w;
    *height = glow_h;
#else
    *width = matrix ? matrix->width * cell + 2 * glow_radius : 0;
    *height = matrix ? matrix->height * cell + 2 * glow_radius : 0;
#endif
}

void weather_face_set_night(float night)
{
    portENTER_CRITICAL(&asked_lock);
    night_wanted = night < 0 ? 0 : night > 1 ? 1 : night;
    shown_t again = asked;
    bool    known = has_asked;
    portEXIT_CRITICAL(&asked_lock);
    /* the weather asked for last is asked for once more: the task looks at the hour when it takes it */
    if (queue && known) xQueueOverwrite(queue, &again);
}

bool weather_face_start(const weather_face_config_t *config)
{
    cfg = *config;
    int symbol_width = cfg.symbol_width;
    if (!symbol_layout(cfg.x, symbol_width) || !temperature_layout(cfg.x + symbol_width, cfg.width - symbol_width)) {
        ESP_LOGE(TAG, "No place for the weather in %dx%d, or no memory", cfg.width, cfg.height);
        return false;
    }
#if CONFIG_CLOCK_FORECAST
    if (!time_layout() || !dgx_morph_glow_set_filter(glow, time_under_symbol, NULL)) {
        ESP_LOGE(TAG, "No memory for the time behind the symbol");
        return false;
    }
#endif
    band_hold = display_hold_create();
    glow_hold = display_hold_create();
    if (!band_hold || !glow_hold) return false;
    queue = xQueueCreate(1, sizeof(shown_t));
    if (!queue) return false;
    return xTaskCreate(weather_face_task, "weather_face", 4096, NULL, tskIDLE_PRIORITY + 2, NULL) == pdPASS;
}
