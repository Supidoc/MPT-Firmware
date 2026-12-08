/************************************************************
 * @file    fake_history.c
 * @brief   In-memory counter history with made-up data, used when the GUI runs without firmware
 *          services (e.g. in the LVGL live preview)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "fake_history.h"
#include <stdbool.h>

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_FAKE_SECONDS_PER_MINUTE 60
#define GUI_FAKE_SECONDS_PER_HOUR 3600

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_fake_history_record(uint8_t id, int32_t delta);
static size_t gui_fake_history_get(uint8_t id, gui_history_range_t range, int32_t *out, size_t max,
                                   time_t *first_bucket_start);
static void gui_fake_history_clear(uint8_t id);
static int32_t gui_fake_history_value(uint8_t id, gui_history_range_t range, size_t index);
static time_t gui_fake_history_start(gui_history_range_t range, time_t now);

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_history_service_t s_fake_history = {
    .record = gui_fake_history_record,
    .get = gui_fake_history_get,
    .clear = gui_fake_history_clear,
    .flush = NULL,
};

/** Buckets per range. */
static const uint8_t s_points[GUI_HISTORY_RANGE_COUNT] = { 60, 24, 7, 30, 12 };
/** Rough size of a made-up bucket per range. */
static const uint16_t s_scale[GUI_HISTORY_RANGE_COUNT] = { 4, 20, 120, 120, 2500 };

static int32_t s_recorded[GUI_COUNTER_MAX]; /**< Net counts recorded, in every current bucket. */
static bool s_cleared[GUI_COUNTER_MAX];     /**< No made-up data any more. */

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

const gui_history_service_t *gui_fake_history(void)
{
    return &s_fake_history;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static void gui_fake_history_record(uint8_t id, int32_t delta)
{
    if (id < GUI_COUNTER_MAX) {
        s_recorded[id] += delta;
    }
}

static size_t gui_fake_history_get(uint8_t id, gui_history_range_t range, int32_t *out, size_t max,
                                   time_t *first_bucket_start)
{
    if (id >= GUI_COUNTER_MAX || range >= GUI_HISTORY_RANGE_COUNT || out == NULL) {
        return 0;
    }

    size_t count = s_points[range];
    count = count < max ? count : max;
    for (size_t i = 0; i < count; i++) {
        out[i] = s_cleared[id] ? 0 : gui_fake_history_value(id, range, i);
    }
    if (count > 0) {
        out[count - 1] += s_recorded[id];
    }
    if (first_bucket_start != NULL) {
        *first_bucket_start = gui_fake_history_start(range, time(NULL));
    }
    return count;
}

static void gui_fake_history_clear(uint8_t id)
{
    if (id < GUI_COUNTER_MAX) {
        s_recorded[id] = 0;
        s_cleared[id] = true;
    }
}

/**
 * @brief A made-up bucket: pseudo-random per counter, range and position, with some empty ones.
 */
static int32_t gui_fake_history_value(uint8_t id, gui_history_range_t range, size_t index)
{
    uint32_t hash = (uint32_t)(id + 1) * 2654435761u ^ (uint32_t)(range + 1) * 40503u ^ (uint32_t)index * 2246822519u;
    hash ^= hash >> 15;
    hash *= 2654435761u;
    hash ^= hash >> 13;
    if (hash % 4 == 0) {
        return 0;
    }
    return (int32_t)((hash >> 8) % s_scale[range]);
}

/**
 * @brief Start time of the first bucket of a range ending now.
 */
static time_t gui_fake_history_start(gui_history_range_t range, time_t now)
{
    struct tm local;
    localtime_r(&now, &local);
    local.tm_sec = 0;
    local.tm_min = 0;
    local.tm_hour = 0;
    local.tm_isdst = -1;

    switch (range) {
    case GUI_HISTORY_RANGE_HOUR:
        return (now / GUI_FAKE_SECONDS_PER_MINUTE - (s_points[range] - 1)) * GUI_FAKE_SECONDS_PER_MINUTE;
    case GUI_HISTORY_RANGE_DAY:
        return (now / GUI_FAKE_SECONDS_PER_HOUR - (s_points[range] - 1)) * GUI_FAKE_SECONDS_PER_HOUR;
    case GUI_HISTORY_RANGE_WEEK:
    case GUI_HISTORY_RANGE_MONTH:
        local.tm_mday -= s_points[range] - 1;
        return mktime(&local);
    case GUI_HISTORY_RANGE_YEAR:
        local.tm_mday = 1;
        local.tm_mon -= s_points[range] - 1;
        return mktime(&local);
    default:
        return now;
    }
}
