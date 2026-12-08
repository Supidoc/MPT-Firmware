/************************************************************
 * @file    counter_store.c
 * @brief   Persists counter values in NVS with debounced writes
 * @author  dg
 * @date    07 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "counter_store.h"
#include <stdio.h>
#include "esp_check.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/timers.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define TAG "counter_store"

#define COUNTER_STORE_NAMESPACE "counters"

/** Time a value must be unchanged before it is written to flash. */
#define COUNTER_STORE_COMMIT_DELAY_MS 1000

/**
 * @brief Stack of the task that writes to flash. NVS writes need well over the 2048 bytes
 *        of the FreeRTOS timer task, so the debounce timer only wakes this task.
 */
#define COUNTER_STORE_TASK_STACK_SIZE 4096
#define COUNTER_STORE_TASK_PRIORITY 2

/** NVS key length including terminator; keys are "cnt0", "cnt1", ... */
#define COUNTER_STORE_KEY_LEN 8

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief Cached state of one counter slot.
 */
typedef struct {
    int32_t pending;   /**< Latest value requested via counter_store_save(). */
    int32_t persisted; /**< Value currently in flash. */
    bool has_persisted;
    bool dirty;
} counter_store_slot_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void counter_store_commit_timer_cb(TimerHandle_t timer);
static void counter_store_task(void *arg);
static void counter_store_commit(void);
static void counter_store_make_key(size_t index, char *key);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/
static nvs_handle_t s_nvs = 0;
static SemaphoreHandle_t s_mutex = NULL;
static TimerHandle_t s_commit_timer = NULL;
static TaskHandle_t s_commit_task = NULL;
static counter_store_slot_t s_slots[COUNTER_STORE_MAX_COUNTERS];

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t counter_store_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition unusable (%s), erasing", esp_err_to_name(err));
        ESP_RETURN_ON_ERROR(nvs_flash_erase(), TAG, "Failed to erase NVS");
        err = nvs_flash_init();
    }
    ESP_RETURN_ON_ERROR(err, TAG, "Failed to initialize NVS");

    ESP_RETURN_ON_ERROR(nvs_open(COUNTER_STORE_NAMESPACE, NVS_READWRITE, &s_nvs), TAG, "Failed to open NVS namespace");

    s_mutex = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create mutex");

    s_commit_timer = xTimerCreate("counter_commit", pdMS_TO_TICKS(COUNTER_STORE_COMMIT_DELAY_MS),
                                  pdFALSE, NULL, counter_store_commit_timer_cb);
    ESP_RETURN_ON_FALSE(s_commit_timer != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create commit timer");

    BaseType_t task_result = xTaskCreate(counter_store_task, "counter_store", COUNTER_STORE_TASK_STACK_SIZE,
                                         NULL, COUNTER_STORE_TASK_PRIORITY, &s_commit_task);
    ESP_RETURN_ON_FALSE(task_result == pdPASS, ESP_ERR_NO_MEM, TAG, "Failed to create commit task");

    for (size_t i = 0; i < COUNTER_STORE_MAX_COUNTERS; i++) {
        char key[COUNTER_STORE_KEY_LEN];
        counter_store_make_key(i, key);
        s_slots[i].has_persisted = nvs_get_i32(s_nvs, key, &s_slots[i].persisted) == ESP_OK;
        s_slots[i].pending = s_slots[i].persisted;
    }

    return ESP_OK;
}

bool counter_store_load(size_t index, int32_t *value)
{
    if (index >= COUNTER_STORE_MAX_COUNTERS || value == NULL || s_mutex == NULL) {
        return false;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool found = s_slots[index].has_persisted;
    if (found) {
        *value = s_slots[index].persisted;
    }
    xSemaphoreGive(s_mutex);

    return found;
}

void counter_store_save(size_t index, int32_t value)
{
    if (index >= COUNTER_STORE_MAX_COUNTERS || s_mutex == NULL) {
        return;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    counter_store_slot_t *slot = &s_slots[index];
    slot->pending = value;
    slot->dirty = !slot->has_persisted || slot->persisted != value;
    bool any_dirty = false;
    for (size_t i = 0; i < COUNTER_STORE_MAX_COUNTERS; i++) {
        any_dirty |= s_slots[i].dirty;
    }
    xSemaphoreGive(s_mutex);

    // (Re)start the debounce window; if nothing differs from flash any more, cancel it
    if (any_dirty) {
        xTimerReset(s_commit_timer, portMAX_DELAY);
    } else {
        xTimerStop(s_commit_timer, portMAX_DELAY);
    }
}

void counter_store_flush(void)
{
    if (s_mutex == NULL) {
        return;
    }

    xTimerStop(s_commit_timer, portMAX_DELAY);
    counter_store_commit();
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Write all dirty slots to NVS and commit.
 */
static void counter_store_commit(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool written = false;
    for (size_t i = 0; i < COUNTER_STORE_MAX_COUNTERS; i++) {
        counter_store_slot_t *slot = &s_slots[i];
        if (!slot->dirty) {
            continue;
        }

        char key[COUNTER_STORE_KEY_LEN];
        counter_store_make_key(i, key);
        esp_err_t err = nvs_set_i32(s_nvs, key, slot->pending);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to write %s: %s", key, esp_err_to_name(err));
            continue;
        }

        slot->persisted = slot->pending;
        slot->has_persisted = true;
        slot->dirty = false;
        written = true;
    }

    if (written) {
        esp_err_t err = nvs_commit(s_nvs);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to commit: %s", esp_err_to_name(err));
        }
    }
    xSemaphoreGive(s_mutex);
}

/**
 * @brief Debounce timer expired. Runs in the FreeRTOS timer task, whose stack is too small
 *        for flash writes, so it only wakes the commit task.
 */
static void counter_store_commit_timer_cb(TimerHandle_t timer)
{
    (void)timer;
    xTaskNotifyGive(s_commit_task);
}

/**
 * @brief Writes pending values to flash whenever the debounce timer fires.
 */
static void counter_store_task(void *arg)
{
    (void)arg;

    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        counter_store_commit();
    }
}

static void counter_store_make_key(size_t index, char *key)
{
    snprintf(key, COUNTER_STORE_KEY_LEN, "cnt%u", (unsigned)index);
}
