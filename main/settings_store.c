/************************************************************
 * @file    settings_store.c
 * @brief   Persists user settings (integers by key) in NVS, written immediately
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "settings_store.h"
#include <stddef.h>
#include "esp_check.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define TAG "settings_store"

#define SETTINGS_STORE_NAMESPACE "settings"

/*****************************
 *     Private Variables     *
 *****************************/
static nvs_handle_t s_nvs = 0;
static SemaphoreHandle_t s_mutex = NULL;
/** Set by settings_store_erase_all(): nothing is written any more until the next boot. */
static bool s_erased = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t settings_store_init(void)
{
    if (s_mutex != NULL) {
        return ESP_OK;
    }

    // Returns ESP_OK at once if counter_store_init() already initialized the partition
    ESP_RETURN_ON_ERROR(nvs_flash_init(), TAG, "NVS not usable");
    ESP_RETURN_ON_ERROR(nvs_open(SETTINGS_STORE_NAMESPACE, NVS_READWRITE, &s_nvs), TAG, "Failed to open NVS namespace");

    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        nvs_close(s_nvs);
        ESP_LOGE(TAG, "Failed to create mutex");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

int32_t settings_store_get_int(const char *key, int32_t def)
{
    if (key == NULL || s_mutex == NULL) {
        return def;
    }

    int32_t value = def;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_err_t err = nvs_get_i32(s_nvs, key, &value);
    xSemaphoreGive(s_mutex);

    if (err != ESP_OK) {
        if (err != ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGW(TAG, "Failed to read %s: %s", key, esp_err_to_name(err));
        }
        return def;
    }

    return value;
}

esp_err_t settings_store_set_int(const char *key, int32_t value)
{
    ESP_RETURN_ON_FALSE(key != NULL, ESP_ERR_INVALID_ARG, TAG, "No key");
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_INVALID_STATE, TAG, "Not initialized");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    int32_t stored = 0;
    esp_err_t err = ESP_OK;
    if (s_erased) {
        err = ESP_ERR_INVALID_STATE;
    } else if (nvs_get_i32(s_nvs, key, &stored) != ESP_OK || stored != value) {
        err = nvs_set_i32(s_nvs, key, value);
        if (err == ESP_OK) {
            err = nvs_commit(s_nvs);
        }
    }
    xSemaphoreGive(s_mutex);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write %s: %s", key, esp_err_to_name(err));
    }
    return err;
}

esp_err_t settings_store_erase_all(void)
{
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_INVALID_STATE, TAG, "Not initialized");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_erased = true;
    esp_err_t err = nvs_erase_all(s_nvs);
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    xSemaphoreGive(s_mutex);

    ESP_RETURN_ON_ERROR(err, TAG, "Failed to erase the settings");
    ESP_LOGW(TAG, "All settings erased");
    return ESP_OK;
}
