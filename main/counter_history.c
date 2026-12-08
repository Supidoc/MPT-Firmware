/************************************************************
 * @file    counter_history.c
 * @brief   Per-counter history of counts in tiered time buckets (minutes, hours, days), kept in
 *          RAM and saved periodically to the "history" NVS partition
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "counter_history.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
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
#define TAG "counter_history"

#define COUNTER_HISTORY_PARTITION "history"
#define COUNTER_HISTORY_NAMESPACE "history"

/** Stored format; a new layout bumps it (older blobs are then dropped). */
#define COUNTER_HISTORY_VERSION 1

/** NVS key length including terminator; keys are "h0", "h1", ... */
#define COUNTER_HISTORY_KEY_LEN 8

#define COUNTER_HISTORY_SAVE_PERIOD_MS (CONFIG_COUNTER_HISTORY_SAVE_MIN * 60 * 1000)

/**
 * @brief Stack of the task that saves to flash. NVS writes need well over the 2048 bytes of the
 *        FreeRTOS timer task, so the save timer only wakes this task.
 */
#define COUNTER_HISTORY_TASK_STACK_SIZE 4096
#define COUNTER_HISTORY_TASK_PRIORITY 2

#define COUNTER_HISTORY_WEEK_DAYS 7
#define COUNTER_HISTORY_MONTH_DAYS 30
#define COUNTER_HISTORY_DAY_HOURS 24
#define COUNTER_HISTORY_YEAR_MONTHS 12

#define COUNTER_HISTORY_SECONDS_PER_MINUTE 60
#define COUNTER_HISTORY_SECONDS_PER_HOUR 3600

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief History of one counter, also its stored blob. Each tier is a ring indexed by time:
 *        bucket of time index t is at t % size, and `*_head` is the time index of the newest
 *        bucket. Minutes and hours count from the epoch (they start on the same second in local
 *        time for whole-hour UTC offsets, and are not disturbed by summer time changes); days are
 *        local calendar days since 1970-01-01.
 */
typedef struct {
    uint8_t version;
    uint8_t reserved[3];
    int32_t minute_head;
    int32_t hour_head;
    int32_t day_head;
    int16_t minutes[COUNTER_HISTORY_MINUTES];
    int16_t hours[COUNTER_HISTORY_HOURS];
    int32_t days[COUNTER_HISTORY_DAYS];
} counter_history_data_t;

/**
 * @brief Time indices of "now" in each tier.
 */
typedef struct {
    int32_t minute;
    int32_t hour;
    int32_t day;
} counter_history_now_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void counter_history_record_at(uint8_t id, int32_t delta, time_t now);
static size_t counter_history_get_at(uint8_t id, counter_history_range_t range, int32_t *out, size_t max,
                                     time_t *first_bucket_start, time_t now);
static size_t counter_history_commit(void);
static void counter_history_save_timer_cb(TimerHandle_t timer);
static void counter_history_task(void *arg);
static void counter_history_make_key(uint8_t id, char *key);
static void counter_history_load(nvs_handle_t handle, uint8_t id);
static counter_history_now_t counter_history_time_index(time_t now);
static void counter_history_advance(counter_history_data_t *data, const counter_history_now_t *now);
static void counter_history_advance16(int16_t *buckets, size_t count, int32_t *head, int32_t now);
static void counter_history_advance32(int32_t *buckets, size_t count, int32_t *head, int32_t now);
static size_t counter_history_pos(int32_t index, size_t count);
static int16_t counter_history_add16(int16_t value, int32_t delta);
static int32_t counter_history_add32(int32_t value, int32_t delta);
static int32_t counter_history_days_from_civil(int32_t year, int32_t month, int32_t day);
static void counter_history_civil_from_days(int32_t days, int32_t *year, int32_t *month, int32_t *day);
static time_t counter_history_local_midnight(int32_t days);
static int32_t counter_history_sum_days(const counter_history_data_t *data, int32_t first, int32_t last);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/
static nvs_handle_t s_nvs = 0;
static SemaphoreHandle_t s_mutex = NULL;
static TimerHandle_t s_save_timer = NULL;
static TaskHandle_t s_save_task = NULL;
/** History, indexed by counter id. */
static counter_history_data_t s_data[COUNTER_STORE_MAX_COUNTERS];
/** Changed since the last save. */
static bool s_dirty[COUNTER_STORE_MAX_COUNTERS];
/** Set by counter_history_erase_all(): nothing is saved any more until the next boot. */
static bool s_erased = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t counter_history_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create mutex");

    // From here on the history works in RAM, even if it cannot be saved
    esp_err_t err = nvs_flash_init_partition(COUNTER_HISTORY_PARTITION);
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "History partition unusable (%s), erasing", esp_err_to_name(err));
        ESP_RETURN_ON_ERROR(nvs_flash_erase_partition(COUNTER_HISTORY_PARTITION), TAG, "Failed to erase");
        err = nvs_flash_init_partition(COUNTER_HISTORY_PARTITION);
    }
    ESP_RETURN_ON_ERROR(err, TAG, "No history partition, the history is not saved");

    nvs_handle_t handle;
    ESP_RETURN_ON_ERROR(nvs_open_from_partition(COUNTER_HISTORY_PARTITION, COUNTER_HISTORY_NAMESPACE, NVS_READWRITE,
                                                &handle), TAG, "Failed to open NVS namespace");

    for (uint8_t id = 0; id < COUNTER_STORE_MAX_COUNTERS; id++) {
        counter_history_load(handle, id);
    }

    s_save_timer = xTimerCreate("history_save", pdMS_TO_TICKS(COUNTER_HISTORY_SAVE_PERIOD_MS), pdTRUE, NULL,
                                counter_history_save_timer_cb);
    ESP_RETURN_ON_FALSE(s_save_timer != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create save timer");

    BaseType_t task_result = xTaskCreate(counter_history_task, "history", COUNTER_HISTORY_TASK_STACK_SIZE,
                                         NULL, COUNTER_HISTORY_TASK_PRIORITY, &s_save_task);
    ESP_RETURN_ON_FALSE(task_result == pdPASS, ESP_ERR_NO_MEM, TAG, "Failed to create save task");

    s_nvs = handle;
    xTimerStart(s_save_timer, portMAX_DELAY);
    return ESP_OK;
}

void counter_history_record(uint8_t id, int32_t delta)
{
    counter_history_record_at(id, delta, time(NULL));
}

size_t counter_history_get(uint8_t id, counter_history_range_t range, int32_t *out, size_t max,
                           time_t *first_bucket_start)
{
    return counter_history_get_at(id, range, out, max, first_bucket_start, time(NULL));
}

esp_err_t counter_history_clear(uint8_t id)
{
    ESP_RETURN_ON_FALSE(id < COUNTER_STORE_MAX_COUNTERS, ESP_ERR_INVALID_ARG, TAG, "Bad id %u", (unsigned)id);
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_INVALID_STATE, TAG, "Not initialized");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memset(&s_data[id], 0, sizeof(s_data[id]));
    s_dirty[id] = false;
    esp_err_t err = ESP_OK;
    if (s_nvs != 0 && !s_erased) {
        char key[COUNTER_HISTORY_KEY_LEN];
        counter_history_make_key(id, key);
        err = nvs_erase_key(s_nvs, key);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            err = ESP_OK;
        } else if (err == ESP_OK) {
            err = nvs_commit(s_nvs);
        }
    }
    xSemaphoreGive(s_mutex);

    ESP_RETURN_ON_ERROR(err, TAG, "Failed to erase the history of %u", (unsigned)id);
    return ESP_OK;
}

esp_err_t counter_history_erase_all(void)
{
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_INVALID_STATE, TAG, "Not initialized");

    if (s_save_timer != NULL) {
        xTimerStop(s_save_timer, portMAX_DELAY);
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_erased = true;
    memset(s_data, 0, sizeof(s_data));
    memset(s_dirty, 0, sizeof(s_dirty));
    esp_err_t err = ESP_OK;
    if (s_nvs != 0) {
        err = nvs_erase_all(s_nvs);
        if (err == ESP_OK) {
            err = nvs_commit(s_nvs);
        }
    }
    xSemaphoreGive(s_mutex);

    ESP_RETURN_ON_ERROR(err, TAG, "Failed to erase the history");
    ESP_LOGW(TAG, "All history erased");
    return ESP_OK;
}

void counter_history_flush(void)
{
    if (s_mutex != NULL) {
        (void)counter_history_commit();
    }
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief counter_history_record() at a given time.
 */
static void counter_history_record_at(uint8_t id, int32_t delta, time_t now)
{
    if (id >= COUNTER_STORE_MAX_COUNTERS || delta == 0 || s_mutex == NULL) {
        return;
    }

    counter_history_now_t index = counter_history_time_index(now);

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    if (!s_erased) {
        counter_history_data_t *data = &s_data[id];
        counter_history_advance(data, &index);
        // After advancing, the head is "now", or newer if the clock went backwards
        size_t minute = counter_history_pos(data->minute_head, COUNTER_HISTORY_MINUTES);
        size_t hour = counter_history_pos(data->hour_head, COUNTER_HISTORY_HOURS);
        size_t day = counter_history_pos(data->day_head, COUNTER_HISTORY_DAYS);
        data->minutes[minute] = counter_history_add16(data->minutes[minute], delta);
        data->hours[hour] = counter_history_add16(data->hours[hour], delta);
        data->days[day] = counter_history_add32(data->days[day], delta);
        s_dirty[id] = true;
    }
    xSemaphoreGive(s_mutex);
}

/**
 * @brief counter_history_get() at a given time. Rotates the rings to now (in RAM only: empty
 *        buckets need no save).
 */
static size_t counter_history_get_at(uint8_t id, counter_history_range_t range, int32_t *out, size_t max,
                                     time_t *first_bucket_start, time_t now)
{
    if (id >= COUNTER_STORE_MAX_COUNTERS || out == NULL || max == 0 || s_mutex == NULL) {
        return 0;
    }

    counter_history_now_t index = counter_history_time_index(now);
    int32_t values[COUNTER_HISTORY_MAX_POINTS];
    size_t count = 0;
    size_t skip = 0; // buckets left out at the start if out is too small: it gets the newest ones
    time_t start = 0;

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    counter_history_data_t *data = &s_data[id];
    counter_history_advance(data, &index);

    switch (range) {
    case COUNTER_HISTORY_RANGE_HOUR: {
        count = COUNTER_HISTORY_MINUTES;
        skip = count > max ? count - max : 0;
        int32_t first = data->minute_head - (int32_t)count + 1;
        for (size_t i = 0; i < count; i++) {
            values[i] = data->minutes[counter_history_pos(first + (int32_t)i, COUNTER_HISTORY_MINUTES)];
        }
        start = ((time_t)first + (time_t)skip) * COUNTER_HISTORY_SECONDS_PER_MINUTE;
        break;
    }
    case COUNTER_HISTORY_RANGE_DAY: {
        count = COUNTER_HISTORY_DAY_HOURS;
        skip = count > max ? count - max : 0;
        int32_t first = data->hour_head - (int32_t)count + 1;
        for (size_t i = 0; i < count; i++) {
            values[i] = data->hours[counter_history_pos(first + (int32_t)i, COUNTER_HISTORY_HOURS)];
        }
        start = ((time_t)first + (time_t)skip) * COUNTER_HISTORY_SECONDS_PER_HOUR;
        break;
    }
    case COUNTER_HISTORY_RANGE_WEEK:
    case COUNTER_HISTORY_RANGE_MONTH: {
        count = range == COUNTER_HISTORY_RANGE_WEEK ? COUNTER_HISTORY_WEEK_DAYS : COUNTER_HISTORY_MONTH_DAYS;
        skip = count > max ? count - max : 0;
        int32_t first = data->day_head - (int32_t)count + 1;
        for (size_t i = 0; i < count; i++) {
            values[i] = data->days[counter_history_pos(first + (int32_t)i, COUNTER_HISTORY_DAYS)];
        }
        start = counter_history_local_midnight(first + (int32_t)skip);
        break;
    }
    case COUNTER_HISTORY_RANGE_YEAR: {
        // Calendar months, the current one last; the day ring reaches back far enough for all of
        // them (from the 1st of the month 11 months ago to today are at most 366 days)
        count = COUNTER_HISTORY_YEAR_MONTHS;
        skip = count > max ? count - max : 0;
        int32_t year, month, day;
        counter_history_civil_from_days(data->day_head, &year, &month, &day);
        int32_t month_index = year * 12 + (month - 1) - (int32_t)count + 1;
        for (size_t i = 0; i < count; i++, month_index++) {
            int32_t first = counter_history_days_from_civil(month_index / 12, month_index % 12 + 1, 1);
            int32_t next = counter_history_days_from_civil((month_index + 1) / 12, (month_index + 1) % 12 + 1, 1);
            if (i == skip) {
                start = counter_history_local_midnight(first);
            }
            values[i] = counter_history_sum_days(data, first, next - 1);
        }
        break;
    }
    default:
        break;
    }
    xSemaphoreGive(s_mutex);

    count -= skip;
    memcpy(out, &values[skip], count * sizeof(values[0]));
    if (first_bucket_start != NULL) {
        *first_bucket_start = start;
    }
    return count;
}

/**
 * @brief Save the history of every changed counter and commit.
 * @return Number of counters saved.
 */
static size_t counter_history_commit(void)
{
    size_t written = 0;

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    for (uint8_t id = 0; id < COUNTER_STORE_MAX_COUNTERS && s_nvs != 0 && !s_erased; id++) {
        if (!s_dirty[id]) {
            continue;
        }

        char key[COUNTER_HISTORY_KEY_LEN];
        counter_history_make_key(id, key);
        s_data[id].version = COUNTER_HISTORY_VERSION;
        esp_err_t err = nvs_set_blob(s_nvs, key, &s_data[id], sizeof(s_data[id]));
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to write %s: %s", key, esp_err_to_name(err));
            continue;
        }
        s_dirty[id] = false;
        written++;
    }

    if (written > 0) {
        esp_err_t err = nvs_commit(s_nvs);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to commit: %s", esp_err_to_name(err));
        }
        ESP_LOGI(TAG, "Saved the history of %u counters", (unsigned)written);
    }
    xSemaphoreGive(s_mutex);

    return written;
}

/**
 * @brief Save period elapsed. Runs in the FreeRTOS timer task, whose stack is too small for flash
 *        writes, so it only wakes the save task.
 */
static void counter_history_save_timer_cb(TimerHandle_t timer)
{
    (void)timer;
    xTaskNotifyGive(s_save_task);
}

/**
 * @brief Saves the changed histories whenever the save timer fires.
 */
static void counter_history_task(void *arg)
{
    (void)arg;

    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        (void)counter_history_commit();
    }
}

static void counter_history_make_key(uint8_t id, char *key)
{
    snprintf(key, COUNTER_HISTORY_KEY_LEN, "h%u", (unsigned)id);
}

/**
 * @brief Load the stored history of an id into s_data; an id without a (valid) one starts empty.
 *        Called from counter_history_init(), before anything else uses s_data.
 */
static void counter_history_load(nvs_handle_t handle, uint8_t id)
{
    char key[COUNTER_HISTORY_KEY_LEN];
    counter_history_make_key(id, key);
    size_t size = sizeof(s_data[id]);
    esp_err_t err = nvs_get_blob(handle, key, &s_data[id], &size);
    if (err == ESP_OK && size == sizeof(s_data[id]) && s_data[id].version == COUNTER_HISTORY_VERSION) {
        return;
    }
    if (err != ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(TAG, "History %s unreadable (%s, %u bytes), dropped", key, esp_err_to_name(err), (unsigned)size);
    }
    memset(&s_data[id], 0, sizeof(s_data[id]));
}

/**
 * @brief Time indices of a point in time: epoch minutes and hours, local calendar day.
 */
static counter_history_now_t counter_history_time_index(time_t now)
{
    struct tm local;
    localtime_r(&now, &local);

    // Floor division, so that times before the epoch (an unset clock) cannot round up
    time_t minutes = now / COUNTER_HISTORY_SECONDS_PER_MINUTE;
    if (now < 0 && now % COUNTER_HISTORY_SECONDS_PER_MINUTE != 0) {
        minutes--;
    }
    time_t hours = now / COUNTER_HISTORY_SECONDS_PER_HOUR;
    if (now < 0 && now % COUNTER_HISTORY_SECONDS_PER_HOUR != 0) {
        hours--;
    }

    return (counter_history_now_t) {
        .minute = (int32_t)minutes,
        .hour = (int32_t)hours,
        .day = counter_history_days_from_civil(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday),
    };
}

/**
 * @brief Rotate all tiers of a history forward to now.
 */
static void counter_history_advance(counter_history_data_t *data, const counter_history_now_t *now)
{
    counter_history_advance16(data->minutes, COUNTER_HISTORY_MINUTES, &data->minute_head, now->minute);
    counter_history_advance16(data->hours, COUNTER_HISTORY_HOURS, &data->hour_head, now->hour);
    counter_history_advance32(data->days, COUNTER_HISTORY_DAYS, &data->day_head, now->day);
}

/**
 * @brief Move a ring's head forward to now and zero the buckets it passes. A now at or before the
 *        head (same bucket, or the clock went backwards) leaves the ring as it is.
 */
static void counter_history_advance16(int16_t *buckets, size_t count, int32_t *head, int32_t now)
{
    if (now <= *head) {
        return;
    }
    if ((int64_t)now - *head >= (int64_t)count) {
        memset(buckets, 0, count * sizeof(buckets[0]));
    } else {
        for (int32_t t = *head + 1; t <= now; t++) {
            buckets[counter_history_pos(t, count)] = 0;
        }
    }
    *head = now;
}

/**
 * @brief counter_history_advance16() for an int32 ring.
 */
static void counter_history_advance32(int32_t *buckets, size_t count, int32_t *head, int32_t now)
{
    if (now <= *head) {
        return;
    }
    if ((int64_t)now - *head >= (int64_t)count) {
        memset(buckets, 0, count * sizeof(buckets[0]));
    } else {
        for (int32_t t = *head + 1; t <= now; t++) {
            buckets[counter_history_pos(t, count)] = 0;
        }
    }
    *head = now;
}

/**
 * @brief Ring position of a time index (also for negative indices).
 */
static size_t counter_history_pos(int32_t index, size_t count)
{
    int32_t pos = index % (int32_t)count;
    return (size_t)(pos < 0 ? pos + (int32_t)count : pos);
}

static int16_t counter_history_add16(int16_t value, int32_t delta)
{
    int32_t sum = (int32_t)value + delta;
    return (int16_t)(sum > INT16_MAX ? INT16_MAX : sum < INT16_MIN ? INT16_MIN : sum);
}

static int32_t counter_history_add32(int32_t value, int32_t delta)
{
    int64_t sum = (int64_t)value + delta;
    return (int32_t)(sum > INT32_MAX ? INT32_MAX : sum < INT32_MIN ? INT32_MIN : sum);
}

/**
 * @brief Days since 1970-01-01 of a proleptic Gregorian date (month 1..12).
 */
static int32_t counter_history_days_from_civil(int32_t year, int32_t month, int32_t day)
{
    year -= month <= 2;
    int32_t era = (year >= 0 ? year : year - 399) / 400;
    int32_t year_of_era = year - era * 400;
    int32_t day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    int32_t day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return era * 146097 + day_of_era - 719468;
}

/**
 * @brief Date of a day count since 1970-01-01 (inverse of counter_history_days_from_civil()).
 */
static void counter_history_civil_from_days(int32_t days, int32_t *year, int32_t *month, int32_t *day)
{
    days += 719468;
    int32_t era = (days >= 0 ? days : days - 146096) / 146097;
    int32_t day_of_era = days - era * 146097;
    int32_t year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    int32_t day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    int32_t mp = (5 * day_of_year + 2) / 153;
    *day = day_of_year - (153 * mp + 2) / 5 + 1;
    *month = mp < 10 ? mp + 3 : mp - 9;
    *year = year_of_era + era * 400 + (*month <= 2);
}

/**
 * @brief Start of a local calendar day.
 */
static time_t counter_history_local_midnight(int32_t days)
{
    int32_t year, month, day;
    counter_history_civil_from_days(days, &year, &month, &day);
    struct tm local = {
        .tm_year = year - 1900,
        .tm_mon = month - 1,
        .tm_mday = day,
        .tm_isdst = -1,
    };
    return mktime(&local);
}

/**
 * @brief Sum of the day buckets first..last that are still in the ring.
 */
static int32_t counter_history_sum_days(const counter_history_data_t *data, int32_t first, int32_t last)
{
    int32_t oldest = data->day_head - COUNTER_HISTORY_DAYS + 1;
    first = first > oldest ? first : oldest;
    last = last < data->day_head ? last : data->day_head;

    int32_t sum = 0;
    for (int32_t t = first; t <= last; t++) {
        sum = counter_history_add32(sum, data->days[counter_history_pos(t, COUNTER_HISTORY_DAYS)]);
    }
    return sum;
}
