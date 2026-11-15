#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "dgx_draw.h"
#include "dgx_hw_font.h"
#include "dgx_lut.h"
#include "dgx_vscreen.h"
#include "fonts/font0ss.h"

#include "display.h"
#include "status_face.h"

static const char *TAG = "status_face";

#define INK 255
/* The pen is this many cells thick, and writes this many cells of effort in a second; it takes away twice as fast. */
#define PEN_CELLS   9.0f
#define WRITE_TEMPO 600.0f
#define ERASE_TEMPO 1200.0f
#define BEND_EFFORT 6.0f
/* A letter stands written so long, and its place is empty so long, before the pen comes back. */
#define STAND_US 400000LL
#define EMPTY_US 250000LL
/* The sign of Wi-Fi has another arc every so long; with all of them it stands for two turns. */
#define ARC_US 300000LL
#define ARCS   3
/* The signs are looked at so often. */
#define STEP_MS 20

enum { SIGN_WIFI, SIGN_TIME, SIGN_WEATHER, SIGNS };

/* a letter on its way: written, standing, taken away, gone */
typedef enum { PEN_WRITES, PEN_STANDS, PEN_ERASES, PEN_AWAY } pen_stage_t;

typedef struct {
    bool             gone;    /* what it waits for has come: the place is empty for good */
    bool             drawn;   /* something of it is in the band */
    int              x;       /* of its place in the band */
    /* the letters */
    const char      *text;
    pen_stage_t      stage;
    int64_t          since_us;
    dgx_hw_writing_t writing;
    /* the sign of Wi-Fi */
    int              arcs;    /* drawn now; -1: nothing */
} sign_t;

static status_face_config_t cfg;
static dgx_font_t          *font;
static dgx_screen_t        *band;
static SemaphoreHandle_t    hold;
static uint16_t             lut[256];
static uint32_t             lut_ink;
static bool                 lut_made;
static portMUX_TYPE         lock = portMUX_INITIALIZER_UNLOCKED;
static float                night_wanted; /* 0: day .. 1: night, under the lock */
static sign_t               signs[SIGNS];
static int                  place;        /* width of the place of a sign */
static int                  pen;
static dgx_hw_context_t     hw;           /* how the letters are written: into the band, at their size, by the pen */
static int                  base_y;       /* of their line in the band */

/*
 * The table of colors for the ink of this moment. The band must be held: the
 * table is a part of what goes to the display. True: the table is another.
 */
static bool recolor(void)
{
    portENTER_CRITICAL(&lock);
    float night = night_wanted;
    portEXIT_CRITICAL(&lock);
    uint32_t ink = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        float part = ((cfg.ink >> shift) & 0xff) * (1 - night) + ((cfg.ink_night >> shift) & 0xff) * night;
        ink |= (uint32_t)lroundf(part) << shift;
    }
    if (lut_made && ink == lut_ink) return false;
    /* paper is color 0 of the band and ink is color 255 */
    dgx_lut_gradient(lut, 0, 256, cfg.paper, ink);
    lut_ink = ink;
    lut_made = true;
    return true;
}

static void clear(sign_t *sign)
{
    if (!sign->drawn) return;
    dgx_fill_rectangle(band, sign->x, 0, place, band->height, 0);
    sign->drawn = false;
}

/* The pen at the start of the letter, to write it or to take it away the way it was written. */
static void pen_begin(sign_t *sign, pen_stage_t stage, int64_t now_us)
{
    sign->stage = stage;
    sign->since_us = now_us;
    if (stage != PEN_WRITES && stage != PEN_ERASES) return;
    /* the pixels the pen paints in the middle of the place */
    int painted_left, painted_width;
    if (!dgx_hw_bounds(&hw, sign->text, &painted_left, NULL, &painted_width, NULL)) return;
    int x = sign->x + (place - painted_width) / 2 - painted_left;
    /* with the paper for ink the pen takes the letter away */
    dgx_hw_context_t pen_now = hw;
    pen_now.color = stage == PEN_WRITES ? INK : 0;
    dgx_hw_writing_begin_with(&sign->writing, &pen_now, x, base_y, sign->text);
}

/* A letter: written by the pen, standing, taken away by it, away for a while, and again. */
static void letter_step(sign_t *sign, int64_t now_us)
{
    float seconds = (now_us - sign->since_us) * 1e-6f;
    switch (sign->stage) {
    case PEN_WRITES:
        sign->drawn = true;
        if (dgx_hw_writing_draw_to(&sign->writing, WRITE_TEMPO * seconds)) pen_begin(sign, PEN_STANDS, now_us);
        break;
    case PEN_STANDS:
        if (now_us - sign->since_us >= STAND_US) pen_begin(sign, PEN_ERASES, now_us);
        break;
    case PEN_ERASES:
        if (dgx_hw_writing_draw_to(&sign->writing, ERASE_TEMPO * seconds)) {
            /* a pen that takes away leaves nothing, but a place cleared is sure to be empty */
            clear(sign);
            pen_begin(sign, PEN_AWAY, now_us);
        }
        break;
    case PEN_AWAY:
        if (now_us - sign->since_us >= EMPTY_US) pen_begin(sign, PEN_WRITES, now_us);
        break;
    }
}

/* The sign of Wi-Fi: a dot, and so many arcs over it. */
static void wifi_draw(sign_t *sign, int arcs)
{
    if (arcs == sign->arcs) return;
    dgx_fill_rectangle(band, sign->x, 0, place, band->height, 0);
    int h = band->height, dot = pen > 1 ? pen / 2 + 1 : 1;
    int cx = sign->x + place / 2, cy = h - 1 - dot;
    dgx_fill_circle(band, cx, cy, DGX_PEN_SOFT | dot, INK);
    for (int i = 1; i <= arcs; ++i) {
        /* a quarter of a turn over the dot; the largest has its top a pen under the top of the band */
        int r = ((cy - pen) * i + ARCS / 2) / ARCS;
        dgx_draw_arc(band, cx, cy, r, r, 45, 135, DGX_PEN_SOFT | pen, INK);
    }
    sign->arcs = arcs;
    sign->drawn = true;
}

static void status_face_task(void *arg)
{
    (void)arg;
    int64_t start_us = esp_timer_get_time();
    for (;;) {
        int64_t now_us = esp_timer_get_time();
        bool    connected = cfg.connected && cfg.connected();
        display_take(hold);
        bool whole = recolor();

        /* the network: until it is there for the first time */
        sign_t *wifi = &signs[SIGN_WIFI];
        if (!wifi->gone) {
            if (connected) {
                clear(wifi);
                wifi->gone = true;
            } else {
                /* no arc, one, two, three, and three once more */
                int turn = (int)((now_us - start_us) / ARC_US) % (ARCS + 2);
                wifi_draw(wifi, turn > ARCS ? ARCS : turn);
            }
        }
        /* the time and the weather are asked for when the network is there */
        for (int i = SIGN_TIME; i < SIGNS; ++i) {
            sign_t *sign = &signs[i];
            if (sign->gone || !wifi->gone) continue;
            bool come = i == SIGN_TIME ? (cfg.has_time && cfg.has_time()) : (cfg.has_weather && cfg.has_weather());
            if (come) {
                clear(sign);
                sign->gone = true;
                continue;
            }
            if (sign->stage == PEN_AWAY && !sign->since_us) pen_begin(sign, PEN_WRITES, now_us);
            letter_step(sign, now_us);
        }

        if (whole) {
            display_show(hold, band, cfg.x, cfg.y, lut);
        } else {
            display_show_changed(hold, band, cfg.x, cfg.y, lut);
        }
        if (signs[SIGN_WIFI].gone && signs[SIGN_TIME].gone && signs[SIGN_WEATHER].gone) break;
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
    ESP_LOGI(TAG, "The network, the time and the weather are there %.1f s after the start: no sign is left",
             (esp_timer_get_time() - start_us) * 1e-6f);
    /* the band is not needed any more, but the display task may still have it on its way */
    display_take(hold);
    display_give(hold);
    dgx_screen_destroy(&band);
    vTaskDelete(NULL);
}

void status_face_set_night(float night)
{
    portENTER_CRITICAL(&lock);
    night_wanted = night < 0 ? 0 : night > 1 ? 1 : night;
    portEXIT_CRITICAL(&lock);
}

bool status_face_start(const status_face_config_t *config)
{
    cfg = *config;
    font = font0ss();
    /* a place is one and a half times as wide as the row is tall */
    place = cfg.height * 3 / 2;
    if (cfg.height < 8 || cfg.width < SIGNS * place) {
        ESP_LOGW(TAG, "No place for the signs in %dx%d", cfg.width, cfg.height);
        return false;
    }
    int left, top, right, bottom;
    if (!dgx_hw_text_box(font, "W", &left, &top, &right, &bottom)) return false;
    /* a capital letter as tall as the row, less a pixel above and under it */
    float scale = (float)(cfg.height - 2) / (bottom - top + 1);
    pen = (int)lroundf(scale * PEN_CELLS);
    if (pen < 1) pen = 1;
    scale = (float)(cfg.height - 2 - pen) / (bottom - top + 1);
    base_y = 1 + (pen + 1) / 2 - (int)lroundf(top * scale);
    band = dgx_vscreen_init(SIGNS * place, cfg.height, 8, DgxScreenRGB);
    hold = band ? display_hold_create() : NULL;
    if (!band || !hold) {
        ESP_LOGE(TAG, "No memory for the signs");
        return false;
    }
    /* a batch that is never closed: the band keeps count of where it has been drawn into */
    dgx_screen_batch_begin(band);
    hw = (dgx_hw_context_t){
        .scr = band,
        .font = font,
        .scale_x = scale,
        .width = DGX_PEN_SOFT | pen,
        .color = INK,
        .pace = dgx_hw_pace(font, BEND_EFFORT),
    };
    for (int i = 0; i < SIGNS; ++i) {
        signs[i].x = i * place;
        signs[i].arcs = -1;
        signs[i].stage = PEN_AWAY;
    }
    signs[SIGN_TIME].text = "Z";
    signs[SIGN_WEATHER].text = "W";
    /* no weather is waited for: its place stays empty */
    if (!cfg.has_weather) signs[SIGN_WEATHER].gone = true;
    ESP_LOGI(TAG, "Signs: %dx%d at %d,%d, a place %d wide, letters %.3f pixels a cell, pen %d", band->width, band->height, cfg.x, cfg.y, place,
             scale, pen);
    return xTaskCreate(status_face_task, "status_face", 4096, NULL, tskIDLE_PRIORITY + 2, NULL) == pdPASS;
}
