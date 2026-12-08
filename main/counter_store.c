/************************************************************
 * @file    counter_store.c
 * @brief   Persists the counter list (ids and names) and the counter values in NVS.
 *          Values are written debounced, list changes immediately.
 * @author  dg
 * @date    07 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "counter_store.h"
#include <stdio.h>
#include <string.h>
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

/**
 * @brief The counter list is one blob: a header (format version, entry count) followed by
 *        `count` fixed-size entries (id, NUL-padded name). A new format bumps the version.
 */
#define COUNTER_STORE_LIST_KEY "list"
#define COUNTER_STORE_LIST_VERSION 1
#define COUNTER_STORE_LIST_HEADER_SIZE 2
#define COUNTER_STORE_LIST_ENTRY_SIZE (1 + COUNTER_NAME_MAX + 1)
#define COUNTER_STORE_LIST_MAX_SIZE \
    (COUNTER_STORE_LIST_HEADER_SIZE + COUNTER_STORE_MAX_COUNTERS * COUNTER_STORE_LIST_ENTRY_SIZE)

/** Counters created when no list is stored; ids 0.. take over the values of fixed-counter firmware. */
#define COUNTER_STORE_DEFAULT_COUNT 3

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief Cached value of one counter id.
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
static void counter_store_make_key(uint8_t id, char *key);
static esp_err_t counter_store_load_list(void);
static esp_err_t counter_store_write_list(const counter_store_info_t *list, size_t count);
static int counter_store_find(uint8_t id);
static bool counter_store_copy_name(char *dst, const char *src);
static esp_err_t counter_store_erase_value(uint8_t id);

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
/** Values, indexed by counter id. */
static counter_store_slot_t s_slots[COUNTER_STORE_MAX_COUNTERS];
/** Counters in display order. */
static counter_store_info_t s_list[COUNTER_STORE_MAX_COUNTERS];
static size_t s_count = 0;
/** Set by counter_store_erase_all(): nothing is written any more until the next boot. */
static bool s_erased = false;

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

    ESP_RETURN_ON_ERROR(counter_store_load_list(), TAG, "Failed to load the counter list");

    for (size_t i = 0; i < s_count; i++) {
        uint8_t id = s_list[i].id;
        char key[COUNTER_STORE_KEY_LEN];
        counter_store_make_key(id, key);
        s_slots[id].has_persisted = nvs_get_i32(s_nvs, key, &s_slots[id].persisted) == ESP_OK;
        s_slots[id].pending = s_slots[id].persisted;
    }

    s_mutex = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create mutex");

    s_commit_timer = xTimerCreate("counter_commit", pdMS_TO_TICKS(COUNTER_STORE_COMMIT_DELAY_MS),
                                  pdFALSE, NULL, counter_store_commit_timer_cb);
    ESP_RETURN_ON_FALSE(s_commit_timer != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create commit timer");

    BaseType_t task_result = xTaskCreate(counter_store_task, "counter_store", COUNTER_STORE_TASK_STACK_SIZE,
                                         NULL, COUNTER_STORE_TASK_PRIORITY, &s_commit_task);
    ESP_RETURN_ON_FALSE(task_result == pdPASS, ESP_ERR_NO_MEM, TAG, "Failed to create commit task");

    return ESP_OK;
}

size_t counter_store_get_list(counter_store_info_t *out, size_t max)
{
    if (out == NULL || s_mutex == NULL) {
        return 0;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    size_t count = s_count < max ? s_count : max;
    memcpy(out, s_list, count * sizeof(s_list[0]));
    xSemaphoreGive(s_mutex);

    return count;
}

bool counter_store_add(const char *name, uint8_t *id)
{
    counter_store_info_t entry = { 0 };
    if (s_mutex == NULL || !counter_store_copy_name(entry.name, name)) {
        return false;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool ok = false;
    if (s_count < COUNTER_STORE_MAX_COUNTERS) {
        // Lowest id not in the list; one exists because the list is not full
        while (counter_store_find(entry.id) >= 0) {
            entry.id++;
        }

        counter_store_info_t list[COUNTER_STORE_MAX_COUNTERS];
        memcpy(list, s_list, s_count * sizeof(s_list[0]));
        list[s_count] = entry;

        // A value left behind by an earlier counter with this id must not reappear
        ok = counter_store_erase_value(entry.id) == ESP_OK && counter_store_write_list(list, s_count + 1) == ESP_OK;
        if (ok) {
            s_list[s_count++] = entry;
            s_slots[entry.id] = (counter_store_slot_t) {
                0
            };
            if (id != NULL) {
                *id = entry.id;
            }
        }
    }
    xSemaphoreGive(s_mutex);

    return ok;
}

bool counter_store_rename(uint8_t id, const char *name)
{
    char new_name[COUNTER_NAME_MAX + 1];
    if (s_mutex == NULL || !counter_store_copy_name(new_name, name)) {
        return false;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool ok = false;
    int index = counter_store_find(id);
    if (index >= 0) {
        counter_store_info_t list[COUNTER_STORE_MAX_COUNTERS];
        memcpy(list, s_list, s_count * sizeof(s_list[0]));
        memcpy(list[index].name, new_name, sizeof(new_name));

        ok = counter_store_write_list(list, s_count) == ESP_OK;
        if (ok) {
            s_list[index] = list[index];
        }
    }
    xSemaphoreGive(s_mutex);

    return ok;
}

bool counter_store_delete(uint8_t id)
{
    if (s_mutex == NULL) {
        return false;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool ok = false;
    int index = counter_store_find(id);
    if (index >= 0) {
        counter_store_info_t list[COUNTER_STORE_MAX_COUNTERS];
        size_t count = 0;
        for (size_t i = 0; i < s_count; i++) {
            if ((int)i != index) {
                list[count++] = s_list[i];
            }
        }

        ok = counter_store_erase_value(id) == ESP_OK && counter_store_write_list(list, count) == ESP_OK;
        if (ok) {
            memcpy(s_list, list, count * sizeof(list[0]));
            s_count = count;
            // Also drops a pending write, so the commit task cannot bring the value back
            s_slots[id] = (counter_store_slot_t) {
                0
            };
        }
    }
    xSemaphoreGive(s_mutex);

    return ok;
}

bool counter_store_load(uint8_t id, int32_t *value)
{
    if (id >= COUNTER_STORE_MAX_COUNTERS || value == NULL || s_mutex == NULL) {
        return false;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool found = counter_store_find(id) >= 0 && s_slots[id].has_persisted;
    if (found) {
        *value = s_slots[id].persisted;
    }
    xSemaphoreGive(s_mutex);

    return found;
}

void counter_store_save(uint8_t id, int32_t value)
{
    if (id >= COUNTER_STORE_MAX_COUNTERS || s_mutex == NULL) {
        return;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool any_dirty = false;
    if (!s_erased && counter_store_find(id) >= 0) {
        counter_store_slot_t *slot = &s_slots[id];
        slot->pending = value;
        slot->dirty = !slot->has_persisted || slot->persisted != value;
    }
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

esp_err_t counter_store_erase_all(void)
{
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_INVALID_STATE, TAG, "Not initialized");

    // Stop the debounce first, so no pending value is written back after the erase
    xTimerStop(s_commit_timer, portMAX_DELAY);

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_erased = true;
    memset(s_slots, 0, sizeof(s_slots));
    s_count = 0;
    esp_err_t err = nvs_erase_all(s_nvs);
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    xSemaphoreGive(s_mutex);

    ESP_RETURN_ON_ERROR(err, TAG, "Failed to erase the counters");
    ESP_LOGW(TAG, "All counters erased");
    return ESP_OK;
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
 * @brief Write all dirty values to NVS and commit. Deleted counters are never dirty.
 */
static void counter_store_commit(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool written = false;
    if (s_erased) {
        xSemaphoreGive(s_mutex);
        return;
    }
    for (size_t i = 0; i < COUNTER_STORE_MAX_COUNTERS; i++) {
        counter_store_slot_t *slot = &s_slots[i];
        if (!slot->dirty) {
            continue;
        }

        char key[COUNTER_STORE_KEY_LEN];
        counter_store_make_key((uint8_t)i, key);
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

static void counter_store_make_key(uint8_t id, char *key)
{
    snprintf(key, COUNTER_STORE_KEY_LEN, "cnt%u", (unsigned)id);
}

/**
 * @brief Read the counter list from NVS into s_list. Without a (valid) stored list, creates and
 *        stores the default counters, which take over the values of fixed-counter firmware.
 *        Called from counter_store_init() before the mutex exists.
 */
static esp_err_t counter_store_load_list(void)
{
    uint8_t blob[COUNTER_STORE_LIST_MAX_SIZE];
    size_t size = sizeof(blob);
    esp_err_t err = nvs_get_blob(s_nvs, COUNTER_STORE_LIST_KEY, blob, &size);

    bool valid = err == ESP_OK && size >= COUNTER_STORE_LIST_HEADER_SIZE && blob[0] == COUNTER_STORE_LIST_VERSION
                 && blob[1] <= COUNTER_STORE_MAX_COUNTERS
                 && size == COUNTER_STORE_LIST_HEADER_SIZE + (size_t)blob[1] * COUNTER_STORE_LIST_ENTRY_SIZE;
    s_count = 0;
    for (size_t i = 0; valid && i < blob[1]; i++) {
        const uint8_t *entry = &blob[COUNTER_STORE_LIST_HEADER_SIZE + i * COUNTER_STORE_LIST_ENTRY_SIZE];
        char name[COUNTER_NAME_MAX + 2]; // the stored name may lack its terminator
        memcpy(name, &entry[1], COUNTER_NAME_MAX + 1);
        name[COUNTER_NAME_MAX + 1] = '\0';

        counter_store_info_t info = { .id = entry[0] };
        valid = info.id < COUNTER_STORE_MAX_COUNTERS && counter_store_find(info.id) < 0
                && counter_store_copy_name(info.name, name);
        s_list[s_count++] = info;
    }
    if (valid) {
        ESP_LOGI(TAG, "Loaded %u counters", (unsigned)s_count);
        return ESP_OK;
    }

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGI(TAG, "No counter list, creating the default counters");
    } else {
        ESP_LOGW(TAG, "Counter list unreadable (%s, %u bytes), creating the default counters",
                 esp_err_to_name(err), (unsigned)size);
    }

    s_count = COUNTER_STORE_DEFAULT_COUNT;
    for (size_t i = 0; i < s_count; i++) {
        s_list[i] = (counter_store_info_t) {
            .id = (uint8_t)i,
        };
        snprintf(s_list[i].name, sizeof(s_list[i].name), "Counter %u", (unsigned)(i + 1));
    }
    return counter_store_write_list(s_list, s_count);
}

/**
 * @brief Store a counter list in NVS and commit.
 */
static esp_err_t counter_store_write_list(const counter_store_info_t *list, size_t count)
{
    if (s_erased) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t blob[COUNTER_STORE_LIST_MAX_SIZE] = { COUNTER_STORE_LIST_VERSION, (uint8_t)count };
    for (size_t i = 0; i < count; i++) {
        uint8_t *entry = &blob[COUNTER_STORE_LIST_HEADER_SIZE + i * COUNTER_STORE_LIST_ENTRY_SIZE];
        entry[0] = list[i].id;
        memcpy(&entry[1], list[i].name, COUNTER_NAME_MAX + 1);
    }

    size_t size = COUNTER_STORE_LIST_HEADER_SIZE + count * COUNTER_STORE_LIST_ENTRY_SIZE;
    ESP_RETURN_ON_ERROR(nvs_set_blob(s_nvs, COUNTER_STORE_LIST_KEY, blob, size), TAG, "Failed to write the counter list");
    ESP_RETURN_ON_ERROR(nvs_commit(s_nvs), TAG, "Failed to commit the counter list");
    return ESP_OK;
}

/**
 * @brief Position of a counter in s_list, or -1 if the id is not in the list.
 */
static int counter_store_find(uint8_t id)
{
    for (size_t i = 0; i < s_count; i++) {
        if (s_list[i].id == id) {
            return (int)i;
        }
    }
    return -1;
}

/**
 * @brief Copy a name, truncated to COUNTER_NAME_MAX bytes, into a COUNTER_NAME_MAX + 1 buffer.
 * @return false (dst untouched) if the name is NULL or empty.
 */
static bool counter_store_copy_name(char *dst, const char *src)
{
    if (src == NULL || src[0] == '\0') {
        return false;
    }

    size_t len = strnlen(src, COUNTER_NAME_MAX);
    memcpy(dst, src, len);
    memset(&dst[len], 0, COUNTER_NAME_MAX + 1 - len); // padded, so the stored blob holds no stale bytes
    return true;
}

/**
 * @brief Erase the stored value of an id; a value that does not exist is not an error.
 */
static esp_err_t counter_store_erase_value(uint8_t id)
{
    char key[COUNTER_STORE_KEY_LEN];
    counter_store_make_key(id, key);
    esp_err_t err = nvs_erase_key(s_nvs, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to erase %s: %s", key, esp_err_to_name(err));
    }
    return err;
}
