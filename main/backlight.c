/************************************************************
 * @file    backlight.c
 * @brief   LCD backlight brightness via LEDC PWM on the LED driver's DIM pin
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "backlight.h"
#include <math.h>
#include <stdbool.h>
#include "sdkconfig.h"
#include "esp_check.h"
#include "driver/ledc.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define TAG "backlight"

#define BACKLIGHT_LEDC_MODE LEDC_LOW_SPEED_MODE
#define BACKLIGHT_LEDC_TIMER LEDC_TIMER_0
#define BACKLIGHT_LEDC_CHANNEL LEDC_CHANNEL_0
#define BACKLIGHT_LEDC_RESOLUTION LEDC_TIMER_13_BIT
/** Duty 2^resolution keeps the output permanently high (100 %). */
#define BACKLIGHT_DUTY_MAX (1U << 13)

/** Perceived brightness ~ duty^(1/gamma); 2.2 makes 10 % steps look roughly even. */
#define BACKLIGHT_GAMMA 2.2f

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static uint32_t backlight_percent_to_duty(uint8_t percent);

/*****************************
 *     Private Variables     *
 *****************************/
static bool s_initialized = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t backlight_init(void)
{
    const ledc_timer_config_t timer_cfg = {
        .speed_mode      = BACKLIGHT_LEDC_MODE,
        .duty_resolution = BACKLIGHT_LEDC_RESOLUTION,
        .timer_num       = BACKLIGHT_LEDC_TIMER,
        .freq_hz         = CONFIG_LCD_BACKLIGHT_PWM_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer_cfg), TAG, "Failed to configure LEDC timer");

    const ledc_channel_config_t channel_cfg = {
        .gpio_num   = CONFIG_LCD_BACKLIGHT_GPIO,
        .speed_mode = BACKLIGHT_LEDC_MODE,
        .channel    = BACKLIGHT_LEDC_CHANNEL,
        .intr_type  = LEDC_INTR_DISABLE,
        .timer_sel  = BACKLIGHT_LEDC_TIMER,
        .duty       = 0, // off until the first frame is drawn
        .hpoint     = 0,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&channel_cfg), TAG, "Failed to configure LEDC channel");

    ESP_RETURN_ON_ERROR(ledc_fade_func_install(0), TAG, "Failed to install LEDC fade service");

    s_initialized = true;
    return ESP_OK;
}

esp_err_t backlight_set_percent(uint8_t percent, uint32_t fade_ms)
{
    ESP_RETURN_ON_FALSE(s_initialized, ESP_ERR_INVALID_STATE, TAG, "Not initialized");

    uint32_t duty = backlight_percent_to_duty(percent);

    // A running fade would otherwise block the next one until it finishes
    ESP_RETURN_ON_ERROR(ledc_fade_stop(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL), TAG, "Failed to stop fade");

    if (fade_ms == 0 || ledc_get_duty(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL) == duty) {
        return ledc_set_duty_and_update(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL, duty, 0);
    }

    ESP_RETURN_ON_ERROR(ledc_set_fade_with_time(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL, duty, (int)fade_ms),
                        TAG, "Failed to set fade");
    return ledc_fade_start(BACKLIGHT_LEDC_MODE, BACKLIGHT_LEDC_CHANNEL, LEDC_FADE_NO_WAIT);
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Map a brightness percentage to a PWM duty with a gamma curve. 0 % gives duty 0 (off),
 *        any other value at least duty 1, so a low setting never turns the backlight off.
 */
static uint32_t backlight_percent_to_duty(uint8_t percent)
{
    if (percent == 0) {
        return 0;
    }
    if (percent >= BACKLIGHT_PERCENT_MAX) {
        return BACKLIGHT_DUTY_MAX;
    }

    float level = (float)percent / (float)BACKLIGHT_PERCENT_MAX;
    uint32_t duty = (uint32_t)lroundf(powf(level, BACKLIGHT_GAMMA) * (float)BACKLIGHT_DUTY_MAX);
    return duty > 0 ? duty : 1;
}
