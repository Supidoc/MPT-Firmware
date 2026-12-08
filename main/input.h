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

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Configure the button GPIOs as inputs with pull-ups.
 * @return ESP_OK on success, otherwise an error from the GPIO driver.
 */
esp_err_t input_init(void);

/**
 * @brief Get the LVGL key of the currently pressed button.
 *        If several buttons are pressed, the one listed first in the key map wins.
 * @return An LV_KEY_* value, or 0 if no button is pressed.
 */
uint32_t input_get_pressed_key(void);

/**
 * @brief Create an LVGL keypad input device that reads the buttons. Must be called from the LVGL task.
 * @param group Group whose focused widget receives the key events; may be NULL.
 * @return The created input device, or NULL on failure.
 */
lv_indev_t *input_create_keypad_indev(lv_group_t *group);

#ifdef __cplusplus
}
#endif
