/************************************************************
 * @file    fake_counter_store.c
 * @brief   In-memory counter store, used when the GUI runs without firmware services
 *          (e.g. in the LVGL live preview)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "fake_counter_store.h"
#include <stdio.h>
#include <string.h>

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_FAKE_COUNTER_DEFAULT_COUNT 3

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_fake_init(void);
static int gui_fake_find(uint8_t id);
static bool gui_fake_copy_name(char *dst, const char *src);
static size_t gui_fake_list(gui_counter_info_t *out, size_t max);
static bool gui_fake_add(const char *name, uint8_t *id);
static bool gui_fake_rename(uint8_t id, const char *name);
static bool gui_fake_remove(uint8_t id);
static bool gui_fake_load(uint8_t id, int32_t *value);
static void gui_fake_save(uint8_t id, int32_t value);

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_counter_store_t s_fake_store = {
    .list = gui_fake_list,
    .add = gui_fake_add,
    .rename = gui_fake_rename,
    .remove = gui_fake_remove,
    .load = gui_fake_load,
    .save = gui_fake_save,
    .flush = NULL,
};
static bool s_initialized = false;
static gui_counter_info_t s_list[GUI_COUNTER_MAX];
static size_t s_count = 0;
static int32_t s_values[GUI_COUNTER_MAX]; /**< Indexed by id. */

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

const gui_counter_store_t *gui_fake_counter_store(void)
{
    gui_fake_init();
    return &s_fake_store;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static void gui_fake_init(void)
{
    if (s_initialized) {
        return;
    }
    s_initialized = true;

    for (size_t i = 0; i < GUI_FAKE_COUNTER_DEFAULT_COUNT; i++) {
        s_list[i].id = (uint8_t)i;
        snprintf(s_list[i].name, sizeof(s_list[i].name), "Counter %u", (unsigned)(i + 1));
    }
    s_count = GUI_FAKE_COUNTER_DEFAULT_COUNT;
}

static int gui_fake_find(uint8_t id)
{
    for (size_t i = 0; i < s_count; i++) {
        if (s_list[i].id == id) {
            return (int)i;
        }
    }
    return -1;
}

static bool gui_fake_copy_name(char *dst, const char *src)
{
    if (src == NULL || src[0] == '\0') {
        return false;
    }

    size_t len = strlen(src);
    len = len < GUI_COUNTER_NAME_MAX ? len : GUI_COUNTER_NAME_MAX;
    memcpy(dst, src, len);
    dst[len] = '\0';
    return true;
}

static size_t gui_fake_list(gui_counter_info_t *out, size_t max)
{
    size_t count = s_count < max ? s_count : max;
    memcpy(out, s_list, count * sizeof(s_list[0]));
    return count;
}

static bool gui_fake_add(const char *name, uint8_t *id)
{
    if (s_count >= GUI_COUNTER_MAX) {
        return false;
    }

    gui_counter_info_t entry = { 0 };
    if (!gui_fake_copy_name(entry.name, name)) {
        return false;
    }
    while (gui_fake_find(entry.id) >= 0) {
        entry.id++;
    }

    s_list[s_count++] = entry;
    s_values[entry.id] = 0;
    if (id != NULL) {
        *id = entry.id;
    }
    return true;
}

static bool gui_fake_rename(uint8_t id, const char *name)
{
    int index = gui_fake_find(id);
    return index >= 0 && gui_fake_copy_name(s_list[index].name, name);
}

static bool gui_fake_remove(uint8_t id)
{
    int index = gui_fake_find(id);
    if (index < 0) {
        return false;
    }

    memmove(&s_list[index], &s_list[index + 1], (s_count - (size_t)index - 1) * sizeof(s_list[0]));
    s_count--;
    return true;
}

static bool gui_fake_load(uint8_t id, int32_t *value)
{
    if (gui_fake_find(id) < 0) {
        return false;
    }
    *value = s_values[id];
    return true;
}

static void gui_fake_save(uint8_t id, int32_t value)
{
    if (gui_fake_find(id) >= 0) {
        s_values[id] = value;
    }
}
