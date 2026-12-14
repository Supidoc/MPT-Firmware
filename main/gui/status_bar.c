/************************************************************
 * @file    status_bar.c
 * @brief   Top status bar: title of the current screen, clock, battery state of charge and charging indicator
 * @author  dg
 * @date    12 Nov 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "status_bar.h"
#include "battery_subjects.h"
#include "clock_widget.h"
#include "gui_theme.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_STATUS_BAR_CHARGE_ICON_GAP 2

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief Battery icon to show from a given state of charge upwards.
 */
typedef struct {
    int32_t min_percent;
    const char *symbol;
} gui_battery_icon_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_battery_label_cb(lv_observer_t *observer, lv_subject_t *subject);
static void gui_battery_charge_cb(lv_observer_t *observer, lv_subject_t *subject);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

static lv_obj_t *s_title = NULL;

/** Ordered from highest to lowest threshold. */
static const gui_battery_icon_t s_battery_icons[] = {
    { 80, LV_SYMBOL_BATTERY_FULL },
    { 60, LV_SYMBOL_BATTERY_3 },
    { 40, LV_SYMBOL_BATTERY_2 },
    { 20, LV_SYMBOL_BATTERY_1 },
    { 0,  LV_SYMBOL_BATTERY_EMPTY },
};

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

lv_obj_t *gui_status_bar_create(lv_obj_t *parent, const gui_clock_service_t *clock)
{
    if (parent == NULL) {
        return NULL;
    }

    gui_battery_subjects_t *battery = gui_battery_subjects();

    lv_obj_t *status_bar = lv_obj_create(parent);
    lv_obj_set_size(status_bar, lv_obj_get_width(parent), GUI_STATUS_BAR_HEIGHT);
    lv_obj_set_style_pad_ver(status_bar, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(status_bar, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(status_bar, 0, LV_STATE_DEFAULT);
    lv_obj_set_scrollable(status_bar, false);

    lv_obj_t *content = lv_obj_create(parent);
    lv_obj_set_size(content, lv_obj_get_width(parent), lv_obj_get_height(parent) - GUI_STATUS_BAR_HEIGHT);
    lv_obj_set_style_pad_all(content, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(content, 0, LV_STATE_DEFAULT);
    lv_obj_align(content, LV_ALIGN_BOTTOM_MID, 0, 0);

    s_title = lv_label_create(status_bar);
    lv_obj_set_width(s_title, GUI_STATUS_BAR_TITLE_WIDTH);
    lv_label_set_long_mode(s_title, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text_static(s_title, "");
    lv_obj_align(s_title, LV_ALIGN_LEFT_MID, 0, 0);

    // Clock in the middle; LVGL keeps it centered as its text width changes
    lv_obj_t *clock_label = gui_clock_widget_create(status_bar, clock);
    lv_obj_align(clock_label, LV_ALIGN_CENTER, 0, 0);

    // Charging icon and battery in a row from the right edge: the row follows their changing
    // widths, and a hidden charging icon takes no space
    lv_obj_t *right = lv_obj_create(status_bar);
    lv_obj_remove_style_all(right);
    lv_obj_set_size(right, LV_SIZE_CONTENT, LV_PCT(100));
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(right, GUI_STATUS_BAR_GAP, 0);
    lv_obj_set_scrollable(right, false);
    lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);

    // Adding an observer calls the callback once, so the label starts with the current value
    lv_obj_t *charge_label = lv_label_create(right);
    lv_label_set_text_static(charge_label, LV_SYMBOL_CHARGE);
    lv_obj_set_style_margin_right(charge_label, GUI_STATUS_BAR_CHARGE_ICON_GAP - GUI_STATUS_BAR_GAP, 0);
    lv_subject_add_observer_obj(battery->is_charging, gui_battery_charge_cb, charge_label, NULL);

    lv_obj_t *battery_label = lv_label_create(right);
    lv_subject_add_observer_obj(battery->state_of_charge_percent, gui_battery_label_cb, battery_label, NULL);

    return content;
}

void gui_status_bar_set_title(const char *title)
{
    if (s_title != NULL) {
        lv_label_set_text_static(s_title, title != NULL ? title : "");
    }
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Update the battery label with the state of charge and a matching battery icon.
 */
static void gui_battery_label_cb(lv_observer_t *observer, lv_subject_t *subject)
{
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    int32_t percent = lv_subject_get_int(subject);

    const char *symbol = LV_SYMBOL_BATTERY_EMPTY;
    for (size_t i = 0; i < sizeof(s_battery_icons) / sizeof(s_battery_icons[0]); i++) {
        if (percent >= s_battery_icons[i].min_percent) {
            symbol = s_battery_icons[i].symbol;
            break;
        }
    }

    lv_label_set_text_fmt(label, "%" LV_PRId32 "%% %s", percent, symbol);
}

/**
 * @brief Show the charging icon only while the battery is charging.
 */
static void gui_battery_charge_cb(lv_observer_t *observer, lv_subject_t *subject)
{
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    lv_obj_set_hidden(label, lv_subject_get_int(subject) == 0);
}
