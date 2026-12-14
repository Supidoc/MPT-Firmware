/************************************************************
 * @file    backlight.h
 * @brief   LCD backlight brightness via LEDC PWM on the LED driver's DIM pin
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Highest brightness accepted by backlight_set_percent(). */
#define BACKLIGHT_PERCENT_MAX 100

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Configure the LEDC timer and channel on CONFIG_LCD_BACKLIGHT_GPIO, starting fully off (duty 0),
 *        and install the fade service. Call once, before the LCD is initialized.
 * @return ESP_OK on success, otherwise an error from the LEDC driver.
 */
esp_err_t backlight_init(void);

/**
 * @brief Set the brightness. The percentage is mapped with a gamma curve so that equal steps look
 *        equally bright; 0 turns the backlight fully off. A fade in progress is replaced.
 *        Not thread-safe: call from one task only (the LVGL task after start-up).
 * @param percent Brightness 0..100; larger values are clamped to 100.
 * @param fade_ms Fade duration in milliseconds; 0 switches immediately. Never blocks for the fade.
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE before backlight_init(), or an LEDC driver error.
 */
esp_err_t backlight_set_percent(uint8_t percent, uint32_t fade_ms);

#ifdef __cplusplus
}
#endif
