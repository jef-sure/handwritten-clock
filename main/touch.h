#pragma once

#include <stdbool.h>

#include "dgx_screen.h"

/*
 * The touch panel of the board, a device of DGX-DI, read by a task of its
 * own: a swipe on the symbol of the weather leafs through the forecast, to
 * the left the next moment, to the right the one before; a double tap there
 * brings the weather of now back at once. A swipe down from the top edge
 * opens the page of settings, as the BOOT button behind the back cover does.
 * The panel has its own bus, I2C: the display task is not touched, the screen
 * is only looked at for its size and orientation. Only with
 * CONFIG_CLOCK_FORECAST.
 */
bool touch_start(const dgx_screen_t *screen);

/*
 * The same panel on the page of settings, where nothing of the clock is on
 * the screen: only a swipe up from the bottom edge counts, and it closes the
 * page, as the BOOT button does there. touch_close_asked() tells it.
 */
bool touch_start_settings(const dgx_screen_t *screen);
bool touch_close_asked(void);
