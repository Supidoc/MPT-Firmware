/************************************************************
 * @file    input.h
 * @brief   Button GPIOs and the LVGL keypad input device built on them
 * @author  dg
 * @date    09 Nov 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Turns the raw button state into what the keypad input device reports to LVGL.
 *        Called from the LVGL task on every read of the keypad.
 * @param key  Key of the pressed button (see input_get_pressed_key()), or 0 if none is pressed.
 * @param data Read data to fill: key, state and continue_reading. key holds the last reported key.
 */
typedef void (*input_key_filter_t)(uint32_t key, lv_indev_data_t *data);

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Configure the button GPIOs as inputs with pull-ups. Buttons set to GPIO -1 are skipped.
 * @return ESP_OK on success, otherwise an error from the GPIO driver.
 */
esp_err_t input_init(void);

/**
 * @brief Get the key of the currently pressed button. The D-pad center reports LV_KEY_ENTER like A;
 *        Select and Start report GUI_KEY_HOME and GUI_KEY_MENU (gui_keys.h).
 *        If several buttons are pressed, the one listed first in the key map wins.
 * @return An LV_KEY_* or GUI_KEY_* value, or 0 if no button is pressed.
 */
uint32_t input_get_pressed_key(void);

/**
 * @brief Create an LVGL keypad input device that reads the buttons. Must be called from the LVGL task.
 *        Only one keypad input device is supported.
 * @param group  Group whose focused widget receives the key events; may be NULL.
 * @param filter Turns every read of the buttons into what LVGL sees (e.g. gui_shell_filter_key(),
 *               which handles the global keys and swallows the key that wakes the screen).
 *               NULL reports the pressed button as it is.
 * @return The created input device, or NULL on failure.
 */
lv_indev_t *input_create_keypad_indev(lv_group_t *group, input_key_filter_t filter);

#ifdef __cplusplus
}
#endif
