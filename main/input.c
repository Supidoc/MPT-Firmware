/************************************************************
 * @file    input.c
 * @brief   Button GPIOs and the LVGL keypad input device built on them
 * @author  dg
 * @date    09 Nov 2026
 ************************************************************/
#ifndef LVGL_LIVE_PREVIEW

/********************
 *     Includes    *
 ********************/
#include "input.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "esp_check.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/

/**
 * @brief Tag for logging
 */
#define TAG "input"

/** Buttons are active low (pulled up, shorted to ground when pressed). */
#define INPUT_BUTTON_PRESSED_LEVEL 0

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief Mapping of one button GPIO to the LVGL key it produces.
 */
typedef struct {
    gpio_num_t gpio;
    uint32_t key;
} input_button_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void input_keypad_read_cb(lv_indev_t *indev, lv_indev_data_t *data);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

/** Key map, in priority order when several buttons are pressed at once. */
static const input_button_t s_buttons[] = {
    { CONFIG_INPUT_BUTTON_UP_GPIO,     LV_KEY_UP },
    { CONFIG_INPUT_BUTTON_DOWN_GPIO,   LV_KEY_DOWN },
    { CONFIG_INPUT_BUTTON_LEFT_GPIO,   LV_KEY_LEFT },
    { CONFIG_INPUT_BUTTON_RIGHT_GPIO,  LV_KEY_RIGHT },
    { CONFIG_INPUT_BUTTON_ENTER_GPIO,  LV_KEY_ENTER },
    { CONFIG_INPUT_BUTTON_ESCAPE_GPIO, LV_KEY_ESC },
    { CONFIG_INPUT_BUTTON_PREV_GPIO,   LV_KEY_PREV },
    { CONFIG_INPUT_BUTTON_NEXT_GPIO,   LV_KEY_NEXT },
};

#define INPUT_BUTTON_COUNT (sizeof(s_buttons) / sizeof(s_buttons[0]))

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t input_init(void)
{
    uint64_t pin_mask = 0;
    for (size_t i = 0; i < INPUT_BUTTON_COUNT; i++) {
        pin_mask |= 1ULL << s_buttons[i].gpio;
    }

    gpio_config_t io_conf = {
        .pin_bit_mask = pin_mask,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };

    ESP_RETURN_ON_ERROR(gpio_config(&io_conf), TAG, "Failed to configure input pins");
    return ESP_OK;
}

uint32_t input_get_pressed_key(void)
{
    for (size_t i = 0; i < INPUT_BUTTON_COUNT; i++) {
        if (gpio_get_level(s_buttons[i].gpio) == INPUT_BUTTON_PRESSED_LEVEL) {
            return s_buttons[i].key;
        }
    }

    return 0;
}

lv_indev_t *input_create_keypad_indev(lv_group_t *group)
{
    lv_indev_t *indev = lv_indev_create();
    if (indev == NULL) {
        return NULL;
    }

    lv_indev_set_type(indev, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(indev, input_keypad_read_cb);
    if (group != NULL) {
        lv_indev_set_group(indev, group);
    }

    return indev;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief LVGL read callback for the keypad input device.
 */
static void input_keypad_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;

    uint32_t key = input_get_pressed_key();
    data->key = key;
    data->state = key != 0 ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->continue_reading = false;
}

#endif
