/************************************************************
 * @file    clock.c
 * @brief   Wall-clock service: keeps the system time in sync with the RTC (which holds UTC)
 *          and applies the configured time zone, so time()/localtime_r() give local time
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "clock.h"
#include <stdlib.h>
#include <sys/time.h>
#include "sdkconfig.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define TAG "clock"

#define CLOCK_TASK_STACK_SIZE 3072
#define CLOCK_TASK_PRIORITY 2

#define CLOCK_SECONDS_PER_DAY 86400

/***************************
 *     Private Typedefs     *
 ***************************/

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void clock_resync_task(void *arg);
static esp_err_t clock_load_from_rtc(void);
static bool clock_utc_tm_to_time(const struct tm *utc, time_t *out);
static int64_t clock_days_from_civil(int year, int month, int day);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/
static const rv8263_handle_t *s_rtc = NULL;
static SemaphoreHandle_t s_mutex = NULL;
static volatile bool s_valid = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t clock_init(const rv8263_handle_t *rtc)
{
    setenv("TZ", CONFIG_CLOCK_TIMEZONE, 1);
    tzset();

    s_mutex = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create mutex");

    s_rtc = rtc;
    if (s_rtc == NULL) {
        ESP_LOGW(TAG, "No RTC: the clock must be set after every boot");
        return ESP_OK;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_err_t err = clock_load_from_rtc();
    xSemaphoreGive(s_mutex);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Reading the RTC failed: %s", esp_err_to_name(err));
    } else if (!s_valid) {
        // Oscillator stopped (battery removed or flat): the registers can't be trusted,
        // so reset them as the app manual recommends and wait for the user to set the time
        ESP_LOGW(TAG, "RTC lost its time; it must be set again");
        if (rv8263_software_reset(s_rtc) != ESP_OK) {
            ESP_LOGE(TAG, "RTC software reset failed");
        }
    }

    BaseType_t result = xTaskCreate(clock_resync_task, "clock_resync", CLOCK_TASK_STACK_SIZE,
                                    NULL, CLOCK_TASK_PRIORITY, NULL);
    ESP_RETURN_ON_FALSE(result == pdPASS, ESP_ERR_NO_MEM, TAG, "Failed to create resync task");

    return ESP_OK;
}

bool clock_is_valid(void)
{
    return s_valid;
}

esp_err_t clock_set_local(const struct tm *local)
{
    ESP_RETURN_ON_FALSE(local != NULL && s_mutex != NULL, ESP_ERR_INVALID_ARG, TAG, "Invalid argument or not initialized");

    struct tm local_copy = *local;
    local_copy.tm_isdst = -1; // let the time zone rules decide whether DST applies
    time_t now = mktime(&local_copy);
    ESP_RETURN_ON_FALSE(now != (time_t) -1, ESP_ERR_INVALID_ARG, TAG, "Invalid local time");

    struct tm utc;
    gmtime_r(&now, &utc);
    ESP_RETURN_ON_FALSE(utc.tm_year >= 100 && utc.tm_year <= 199, ESP_ERR_INVALID_ARG, TAG, "Year out of range");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_err_t err = ESP_OK;
    if (s_rtc != NULL) {
        err = rv8263_set_time(s_rtc, &utc);
    }
    if (err == ESP_OK) {
        struct timeval tv = { .tv_sec = now, .tv_usec = 0 };
        settimeofday(&tv, NULL);
        s_valid = true;
    }
    xSemaphoreGive(s_mutex);

    ESP_RETURN_ON_ERROR(err, TAG, "Failed to write the RTC");
    ESP_LOGI(TAG, "Clock set to %04d-%02d-%02d %02d:%02d:%02d UTC", utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
             utc.tm_hour, utc.tm_min, utc.tm_sec);
    return ESP_OK;
}

esp_err_t clock_invalidate(void)
{
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_INVALID_STATE, TAG, "Not initialized");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_valid = false;
    esp_err_t err = ESP_OK;
    if (s_rtc != NULL) {
        // The RV-8263-C8 manual documents OS (Seconds bit 7) as set by the hardware when the
        // oscillator stops and cleared by software, but not as settable by a write. A software
        // reset sets every register to its reset value, which for Seconds includes OS = 1; the
        // next boot then reads the time as invalid.
        err = rv8263_software_reset(s_rtc);
    }
    xSemaphoreGive(s_mutex);

    ESP_RETURN_ON_ERROR(err, TAG, "Failed to reset the RTC");
    ESP_LOGW(TAG, "Clock invalidated");
    return ESP_OK;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Periodically correct the system time from the RTC, which is the more accurate clock.
 */
static void clock_resync_task(void *arg)
{
    (void)arg;

    while (true) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_CLOCK_RESYNC_PERIOD_MIN * 60U * 1000U));

        xSemaphoreTake(s_mutex, portMAX_DELAY);
        esp_err_t err = clock_load_from_rtc();
        xSemaphoreGive(s_mutex);

        if (err != ESP_OK) {
            ESP_LOGW(TAG, "RTC resync failed: %s", esp_err_to_name(err));
        }
    }
}

/**
 * @brief Read the RTC and, if its time is valid, set the system time from it.
 *        Updates s_valid. Caller holds s_mutex.
 */
static esp_err_t clock_load_from_rtc(void)
{
    struct tm utc;
    bool rtc_valid = false;
    ESP_RETURN_ON_ERROR(rv8263_get_time(s_rtc, &utc, &rtc_valid), TAG, "Failed to read RTC");

    time_t now;
    if (!rtc_valid || !clock_utc_tm_to_time(&utc, &now)) {
        s_valid = false;
        return ESP_OK;
    }

    struct timeval tv = { .tv_sec = now, .tv_usec = 0 };
    settimeofday(&tv, NULL);
    s_valid = true;
    return ESP_OK;
}

/**
 * @brief Convert a UTC broken-down time to time_t without touching the TZ (mktime would apply it).
 * @return false if a field is out of range.
 */
static bool clock_utc_tm_to_time(const struct tm *utc, time_t *out)
{
    if (utc->tm_mon < 0 || utc->tm_mon > 11 || utc->tm_mday < 1 || utc->tm_mday > 31
            || utc->tm_hour < 0 || utc->tm_hour > 23 || utc->tm_min < 0 || utc->tm_min > 59
            || utc->tm_sec < 0 || utc->tm_sec > 59) {
        return false;
    }

    int64_t days = clock_days_from_civil(utc->tm_year + 1900, utc->tm_mon + 1, utc->tm_mday);
    *out = (time_t)(days * CLOCK_SECONDS_PER_DAY + utc->tm_hour * 3600 + utc->tm_min * 60 + utc->tm_sec);
    return true;
}

/**
 * @brief Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's algorithm).
 */
static int64_t clock_days_from_civil(int year, int month, int day)
{
    year -= month <= 2;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const int64_t yoe = year - era * 400;
    const int64_t doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
