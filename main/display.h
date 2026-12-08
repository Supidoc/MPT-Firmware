/************************************************************
 * @file    display.h
 * @brief   NV3007 LCD over SPI2 and the LVGL task that drives it
 * @author  dg
 * @date    01 Oct 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "lvgl.h"
#include "esp_err.h"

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
 * @brief Called once from the LVGL task after LVGL and the display are initialized.
 *        Build the UI and turn the backlight on here (the display driver leaves it alone).
 * @param display The LVGL display.
 */
typedef void (*lcd_ready_cb_t)(lv_display_t *display);

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Initialize the LCD display
 * Starts the LCD task, which adds the SPI device to the bus, initializes LVGL, calls on_ready
 * and then runs the LVGL timer handler. The SPI2 bus must already be initialized.
 * @param on_ready Callback to build the UI from the LVGL task; may be NULL.
 * @return ESP_OK on success, or ESP_ERR_NO_MEM if the task could not be created.
 */
esp_err_t lcd_init(lcd_ready_cb_t on_ready);

/**
 * @brief Get the LVGL display handle
 * @return The display, or NULL if the LCD is not initialized yet.
 */
lv_display_t *lcd_get_display(void);

#ifdef __cplusplus
}
#endif
