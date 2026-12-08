/************************************************************
 * @file    set_time_dialog.c
 * @brief   Modal dialog for setting the local date and time with the keypad
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "set_time_dialog.h"
#include <time.h>
#include "lvgl.h"
#include "gui_theme.h"
#include "modal.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_SET_TIME_DEFAULT_YEAR 2026
#define GUI_SET_TIME_MIN_YEAR 2000 /* range of the RTC */
#define GUI_SET_TIME_MAX_YEAR 2099

/***************************
 *     Private Typedefs     *
 ***************************/

/** Editable fields, in focus order. */
typedef enum {
    GUI_TIME_FIELD_HOUR,
    GUI_TIME_FIELD_MINUTE,
    GUI_TIME_FIELD_DAY,
    GUI_TIME_FIELD_MONTH,
    GUI_TIME_FIELD_YEAR,
    GUI_TIME_FIELD_COUNT,
} gui_time_field_id_t;

/**
 * @brief Layout and range of one field. The day's upper limit follows month and year.
 */
typedef struct {
    int32_t min;
    int32_t max;
    int32_t width;
    const char *format;
    const char *separator; /**< Text placed after the field; NULL for none. */
} gui_time_field_desc_t;

/**
 * @brief State of the open dialog.
 */
typedef struct {
    gui_modal_t *modal;
    const gui_clock_service_t *clock;
    gui_set_time_saved_cb_t on_saved;
    void *user_data;
    int32_t values[GUI_TIME_FIELD_COUNT];
    lv_obj_t *labels[GUI_TIME_FIELD_COUNT];
    lv_obj_t *btn_save;
} gui_set_time_dialog_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_set_time_load_initial(int32_t values[GUI_TIME_FIELD_COUNT]);
static void gui_set_time_create_field(lv_obj_t *row, gui_time_field_id_t id);
static lv_obj_t *gui_set_time_add_button(const char *text, lv_event_cb_t clicked_cb);
static void gui_set_time_update_label(gui_time_field_id_t id);
static void gui_set_time_step(gui_time_field_id_t id, int32_t delta);
static void gui_set_time_clamp_day(void);
static int32_t gui_set_time_days_in_month(int32_t month, int32_t year);
static void gui_set_time_close(void);
static void gui_set_time_save_cb(lv_event_t *e);
static void gui_set_time_cancel_cb(lv_event_t *e);
static void gui_set_time_field_key_cb(lv_event_t *e);
static void gui_set_time_button_key_cb(lv_event_t *e);
static void gui_set_time_modal_cancel_cb(void *user_data);

/*****************************
 *     Private Variables     *
 *****************************/

static const gui_time_field_desc_t s_fields[GUI_TIME_FIELD_COUNT] = {
    [GUI_TIME_FIELD_HOUR]   = { 0,  23, GUI_TIME_FIELD_WIDTH,      "%02" LV_PRId32, ":" },
    [GUI_TIME_FIELD_MINUTE] = { 0,  59, GUI_TIME_FIELD_WIDTH,      "%02" LV_PRId32, NULL },
    [GUI_TIME_FIELD_DAY]    = { 1,  31, GUI_TIME_FIELD_WIDTH,      "%02" LV_PRId32, "." },
    [GUI_TIME_FIELD_MONTH]  = { 1,  12, GUI_TIME_FIELD_WIDTH,      "%02" LV_PRId32, "." },
    [GUI_TIME_FIELD_YEAR]   = { GUI_SET_TIME_MIN_YEAR, GUI_SET_TIME_MAX_YEAR, GUI_TIME_YEAR_FIELD_WIDTH, "%04" LV_PRId32, NULL },
};

/** The open dialog. Only one modal can be open at a time, so one static state suffices. */
static gui_set_time_dialog_t s_dialog;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

bool gui_set_time_dialog_show(const gui_clock_service_t *clock, gui_set_time_saved_cb_t on_saved, void *user_data, bool keep_open)
{
    gui_modal_t *modal = gui_modal_create(GUI_SET_TIME_DIALOG_WIDTH);
    if (modal == NULL) {
        return false;
    }

    s_dialog = (gui_set_time_dialog_t) {
        .modal = modal,
        .clock = clock,
        .on_saved = on_saved,
        .user_data = user_data,
    };
    gui_modal_set_cancel_cb(modal, gui_set_time_modal_cancel_cb, NULL);
    gui_modal_set_keep_open(modal, keep_open);

    bool valid = clock == NULL || clock->is_valid == NULL || clock->is_valid();
    if (valid) {
        gui_set_time_load_initial(s_dialog.values);
    } else {
        s_dialog.values[GUI_TIME_FIELD_HOUR] = 0;
        s_dialog.values[GUI_TIME_FIELD_MINUTE] = 0;
        s_dialog.values[GUI_TIME_FIELD_DAY] = 1;
        s_dialog.values[GUI_TIME_FIELD_MONTH] = 1;
        s_dialog.values[GUI_TIME_FIELD_YEAR] = GUI_SET_TIME_DEFAULT_YEAR;
    }

    // No msgbox header bar: it would make the dialog fill the whole 142 px screen height
    lv_obj_t *box = gui_modal_get_box(modal);
    lv_obj_t *content = lv_msgbox_get_content(box);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(content, GUI_TIME_FIELD_GAP, 0);
    lv_obj_t *title = lv_label_create(content);
    lv_label_set_text_static(title, valid ? "Set time" : "Clock not set - please set the time");

    // One row: HH : MM   DD . MM . YYYY
    lv_obj_t *row = lv_obj_create(content);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, GUI_TIME_FIELD_GAP, 0);
    for (int i = 0; i < GUI_TIME_FIELD_COUNT; i++) {
        gui_set_time_create_field(row, (gui_time_field_id_t) i);
    }

    gui_set_time_add_button("Cancel", gui_set_time_cancel_cb);
    s_dialog.btn_save = gui_set_time_add_button("Save", gui_set_time_save_cb);

    // Tighter than the theme's padding: a smaller box is faster to draw and to uncover again
    lv_obj_set_style_pad_ver(content, GUI_SET_TIME_DIALOG_PAD, 0);
    lv_obj_set_style_pad_ver(lv_msgbox_get_footer(box), GUI_SET_TIME_DIALOG_PAD, 0);

    gui_modal_show(modal, lv_obj_get_parent(s_dialog.labels[GUI_TIME_FIELD_HOUR]));
    return true;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Fill the fields from the current local time, limited to the RTC's year range.
 */
static void gui_set_time_load_initial(int32_t values[GUI_TIME_FIELD_COUNT])
{
    time_t now = time(NULL);
    struct tm local;
    localtime_r(&now, &local);

    values[GUI_TIME_FIELD_HOUR] = local.tm_hour;
    values[GUI_TIME_FIELD_MINUTE] = local.tm_min;
    values[GUI_TIME_FIELD_DAY] = local.tm_mday;
    values[GUI_TIME_FIELD_MONTH] = local.tm_mon + 1;
    values[GUI_TIME_FIELD_YEAR] = LV_CLAMP(GUI_SET_TIME_MIN_YEAR, local.tm_year + 1900, GUI_SET_TIME_MAX_YEAR);
}

/**
 * @brief Create one focusable value field (and its trailing separator) in the row.
 */
static void gui_set_time_create_field(lv_obj_t *row, gui_time_field_id_t id)
{
    const gui_time_field_desc_t *desc = &s_fields[id];

    lv_obj_t *field = lv_button_create(row);
    lv_obj_set_size(field, desc->width, GUI_TIME_FIELD_HEIGHT);
    lv_obj_set_style_pad_all(field, 0, 0);
    lv_obj_set_style_shadow_width(field, 0, 0);
    // The focused field is filled with the focus color; the theme's outline would spill outside
    lv_obj_set_style_bg_color(field, lv_color_hex(GUI_COLOR_FIELD_BG), 0);
    lv_obj_set_style_bg_color(field, lv_color_hex(GUI_COLOR_FOCUS), LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(field, 0, LV_STATE_FOCUS_KEY);
    lv_obj_add_event_cb(field, gui_set_time_field_key_cb, LV_EVENT_KEY, (void *)(uintptr_t) id);
    lv_group_add_obj(gui_modal_get_group(s_dialog.modal), field);

    lv_obj_t *label = lv_label_create(field);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_18, 0);
    lv_obj_center(label);
    s_dialog.labels[id] = label;
    gui_set_time_update_label(id);

    if (desc->separator != NULL) {
        lv_obj_t *sep = lv_label_create(row);
        lv_obj_set_style_text_font(sep, &lv_font_montserrat_18, 0);
        lv_label_set_text_static(sep, desc->separator);
    } else if (id == GUI_TIME_FIELD_MINUTE) {
        // Wider gap between time and date
        lv_obj_set_style_margin_right(field, GUI_TIME_DATE_GAP, 0);
    }
}

/**
 * @brief Create a footer button that is part of the dialog's focus group.
 */
static lv_obj_t *gui_set_time_add_button(const char *text, lv_event_cb_t clicked_cb)
{
    lv_obj_t *btn = lv_msgbox_add_footer_button(gui_modal_get_box(s_dialog.modal), text);
    lv_obj_set_style_border_color(btn, lv_color_hex(GUI_COLOR_FOCUS), LV_STATE_FOCUSED);
    lv_obj_add_event_cb(btn, clicked_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(btn, gui_set_time_button_key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(gui_modal_get_group(s_dialog.modal), btn);
    return btn;
}

static void gui_set_time_update_label(gui_time_field_id_t id)
{
    lv_label_set_text_fmt(s_dialog.labels[id], s_fields[id].format, s_dialog.values[id]);
}

/**
 * @brief Change a field by delta, wrapping around at its limits.
 */
static void gui_set_time_step(gui_time_field_id_t id, int32_t delta)
{
    int32_t min = s_fields[id].min;
    int32_t max = s_fields[id].max;
    if (id == GUI_TIME_FIELD_DAY) {
        max = gui_set_time_days_in_month(s_dialog.values[GUI_TIME_FIELD_MONTH], s_dialog.values[GUI_TIME_FIELD_YEAR]);
    }

    int32_t value = s_dialog.values[id] + delta;
    if (value > max) {
        value = min;
    } else if (value < min) {
        value = max;
    }
    s_dialog.values[id] = value;
    gui_set_time_update_label(id);

    if (id == GUI_TIME_FIELD_MONTH || id == GUI_TIME_FIELD_YEAR) {
        gui_set_time_clamp_day();
    }
}

/**
 * @brief Keep the day valid after month or year changed (e.g. 31.03. -> 30.04.).
 */
static void gui_set_time_clamp_day(void)
{
    int32_t max = gui_set_time_days_in_month(s_dialog.values[GUI_TIME_FIELD_MONTH], s_dialog.values[GUI_TIME_FIELD_YEAR]);
    if (s_dialog.values[GUI_TIME_FIELD_DAY] > max) {
        s_dialog.values[GUI_TIME_FIELD_DAY] = max;
        gui_set_time_update_label(GUI_TIME_FIELD_DAY);
    }
}

static int32_t gui_set_time_days_in_month(int32_t month, int32_t year)
{
    static const int8_t days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    if (month == 2 && leap) {
        return 29;
    }
    return days[(month - 1) % 12];
}

static void gui_set_time_close(void)
{
    if (s_dialog.modal == NULL) {
        return;
    }
    gui_modal_t *modal = s_dialog.modal;
    s_dialog.modal = NULL;
    gui_modal_close(modal);
}

/**
 * @brief Save the entered time. On error the dialog stays open so the user can retry.
 */
static void gui_set_time_save_cb(lv_event_t *e)
{
    (void)e;
    if (s_dialog.modal == NULL) {
        return;
    }

    const gui_clock_service_t *clock = s_dialog.clock;
    if (clock != NULL && clock->set_local != NULL) {
        struct tm local = {
            .tm_sec = 0,
            .tm_min = s_dialog.values[GUI_TIME_FIELD_MINUTE],
            .tm_hour = s_dialog.values[GUI_TIME_FIELD_HOUR],
            .tm_mday = s_dialog.values[GUI_TIME_FIELD_DAY],
            .tm_mon = s_dialog.values[GUI_TIME_FIELD_MONTH] - 1,
            .tm_year = s_dialog.values[GUI_TIME_FIELD_YEAR] - 1900,
            .tm_isdst = -1,
        };
        if (!clock->set_local(&local)) {
            lv_label_set_text_static(lv_obj_get_child(s_dialog.btn_save, 0), "Retry");
            return;
        }
    }

    gui_set_time_saved_cb_t on_saved = s_dialog.on_saved;
    void *user_data = s_dialog.user_data;
    gui_set_time_close();
    if (on_saved != NULL) {
        on_saved(user_data);
    }
}

static void gui_set_time_cancel_cb(lv_event_t *e)
{
    (void)e;
    gui_set_time_close();
}

/**
 * @brief Up/Down change the value; Left/Right move between fields; Esc cancels.
 *        Prev/Next are handled by the keypad input device itself. Enter is not used for moving:
 *        LVGL sends the click on key release to whatever is focused then, e.g. Save.
 */
static void gui_set_time_field_key_cb(lv_event_t *e)
{
    gui_time_field_id_t id = (gui_time_field_id_t)(uintptr_t) lv_event_get_user_data(e);
    lv_group_t *group = gui_modal_get_group(s_dialog.modal);

    switch (lv_event_get_key(e)) {
    case LV_KEY_UP:
        gui_set_time_step(id, 1);
        break;
    case LV_KEY_DOWN:
        gui_set_time_step(id, -1);
        break;
    case LV_KEY_LEFT:
        lv_group_focus_prev(group);
        break;
    case LV_KEY_RIGHT:
        lv_group_focus_next(group);
        break;
    case LV_KEY_ESC:
        gui_set_time_close();
        break;
    default:
        break;
    }
}

/**
 * @brief Esc cancels; arrow keys move between the footer buttons and back to the fields.
 */
static void gui_set_time_button_key_cb(lv_event_t *e)
{
    lv_group_t *group = gui_modal_get_group(s_dialog.modal);

    switch (lv_event_get_key(e)) {
    case LV_KEY_ESC:
        gui_set_time_close();
        break;
    case LV_KEY_LEFT:
    case LV_KEY_UP:
        lv_group_focus_prev(group);
        break;
    case LV_KEY_RIGHT:
    case LV_KEY_DOWN:
        lv_group_focus_next(group);
        break;
    default:
        break;
    }
}

/**
 * @brief Cancelled from outside (see gui_modal_cancel_open()): close without saving.
 */
static void gui_set_time_modal_cancel_cb(void *user_data)
{
    (void)user_data;
    gui_set_time_close();
}
