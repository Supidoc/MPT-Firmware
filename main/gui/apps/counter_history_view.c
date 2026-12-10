/************************************************************
 * @file    counter_history_view.c
 * @brief   History view of the counter app: a line chart of a counter's value at the end of each
 *          minute, hour, day or month, shown in the app's content area
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "counter_history_view.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "action_dialog.h"
#include "counter_app.h"
#include "confirm_dialog.h"
#include "gui_theme.h"
#include "shell.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_HISTORY_TITLE_SUFFIX " - History"
#define GUI_HISTORY_TITLE_SHORT "History"
#define GUI_HISTORY_TEXT_MAX 48   /* confirmation question */
#define GUI_HISTORY_LABEL_MAX 12  /* x-axis labels: one per month in the Year range */
#define GUI_HISTORY_LABEL_LEN 24  /* "23:45", "28.11.", room for any int */
#define GUI_HISTORY_STATS_LEN 48
#define GUI_HISTORY_LINE_WIDTH 2
#define GUI_HISTORY_REFRESH_MARGIN_MS 500 /* refresh just after the minute changed */
#define GUI_HISTORY_MONTH_LABEL_STEP 7    /* Month range: a date every week, ending today */
#define GUI_HISTORY_HOUR_LABEL_STEP 15    /* Hour range: a time every quarter hour */
#define GUI_HISTORY_DAY_LABEL_STEP 6      /* Day range: every 6 hours */
#define GUI_HISTORY_SECONDS_PER_MINUTE 60
#define GUI_HISTORY_SECONDS_PER_HOUR 3600
#define GUI_HISTORY_MS_PER_SECOND 1000

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief Fixed properties of a range.
 */
typedef struct {
    const char *name;  /**< Selector entry. */
    const char *span;  /**< Text above the chart. */
} gui_history_range_info_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_history_init_styles(void);
static void gui_history_create_selector(lv_obj_t *parent);
static void gui_history_set_title(void);
static bool gui_history_title_fits(const char *title);
static void gui_history_refresh(bool force);
static void gui_history_update_labels(size_t count);
static bool gui_history_label_text(size_t index, size_t count, char *text);
static void gui_history_set_label_text(lv_obj_t *label, const char *text);
static void gui_history_key_cb(lv_event_t *e);
static void gui_history_timer_cb(lv_timer_t *timer);
static uint32_t gui_history_ms_to_next_minute(void);
static void gui_history_back_async_cb(void *user_data);
static void gui_history_action_cb(size_t index, void *user_data);
static void gui_history_confirm_async_cb(void *user_data);
static void gui_history_clear_confirmed_cb(void *user_data);

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_history_range_info_t s_ranges[GUI_HISTORY_RANGE_COUNT] = {
    [GUI_HISTORY_RANGE_HOUR]  = { "Hour", "Last 60 minutes" },
    [GUI_HISTORY_RANGE_DAY]   = { "Day", "Last 24 hours" },
    [GUI_HISTORY_RANGE_WEEK]  = { "Week", "Last 7 days" },
    [GUI_HISTORY_RANGE_MONTH] = { "Month", "Last 30 days" },
    [GUI_HISTORY_RANGE_YEAR]  = { "Year", "Last 12 months" },
};

static const char *const s_weekdays[] = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" };
static const char *const s_months[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};
static const char *const s_menu_names[] = { "Clear history" };

static const gui_history_service_t *s_history = NULL;
static const gui_counter_info_t *s_list = NULL;
static size_t s_count = 0;
static size_t s_index = 0;
static gui_counter_history_back_cb_t s_on_back = NULL;
static gui_history_range_t s_range = GUI_HISTORY_RANGE_WEEK; /**< Kept while the view is closed. */
static char s_title[GUI_COUNTER_NAME_MAX + sizeof(GUI_HISTORY_TITLE_SUFFIX)];

/* Objects while the view is shown, else NULL */
static lv_obj_t *s_page = NULL;
static lv_obj_t *s_span_label = NULL;
static lv_obj_t *s_stats_label = NULL;
static lv_obj_t *s_chart = NULL;
static lv_chart_series_t *s_series = NULL;
static lv_obj_t *s_labels[GUI_HISTORY_LABEL_MAX];
static lv_obj_t *s_selector[GUI_HISTORY_RANGE_COUNT];
static lv_timer_t *s_timer = NULL;

/* What the chart shows, to redraw only when it changes */
static int32_t s_values[GUI_HISTORY_MAX_POINTS];
static size_t s_shown_count = 0;
static time_t s_first_start = 0;

/* Styles shared by the view's labels: local styles would cost LVGL heap */
static lv_style_t s_secondary_style;
static lv_style_t s_axis_label_style;
static lv_style_t s_range_style;
static lv_style_t s_range_selected_style;
static bool s_styles_ready = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_counter_history_show(lv_obj_t *content, lv_group_t *group, const gui_history_service_t *history,
                              const gui_counter_info_t *list, size_t count, size_t index,
                              gui_counter_history_back_cb_t on_back)
{
    if (content == NULL || history == NULL || list == NULL || count == 0) {
        return;
    }
    gui_counter_history_close();
    gui_history_init_styles();

    s_history = history;
    s_list = list;
    s_count = count;
    s_index = index < count ? index : count - 1;
    s_on_back = on_back;

    // One plain object takes the focus and receives the keys
    s_page = lv_obj_create(content);
    lv_obj_remove_style_all(s_page);
    lv_obj_set_size(s_page, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(s_page, false);
    lv_obj_set_scroll_on_focus(s_page, false);
    lv_obj_add_event_cb(s_page, gui_history_key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(group, s_page);

    s_span_label = lv_label_create(s_page);
    lv_obj_add_style(s_span_label, &s_secondary_style, 0);
    lv_obj_set_pos(s_span_label, GUI_PANEL_PADDING, GUI_HISTORY_HEADER_Y);

    s_stats_label = lv_label_create(s_page);
    lv_label_set_text_static(s_stats_label, "");
    lv_obj_align(s_stats_label, LV_ALIGN_TOP_RIGHT, -GUI_PANEL_PADDING, GUI_HISTORY_HEADER_Y);

    // Without theme styles: no background, border or division lines. A plain line without point
    // markers; the vertical padding keeps the line whole at the lowest and highest value.
    s_chart = lv_chart_create(s_page);
    lv_obj_remove_style_all(s_chart);
    lv_obj_set_size(s_chart, GUI_HISTORY_CHART_WIDTH, GUI_HISTORY_CHART_HEIGHT);
    lv_obj_set_pos(s_chart, GUI_PANEL_PADDING, GUI_HISTORY_CHART_Y);
    lv_obj_set_scrollable(s_chart, false);
    lv_obj_set_style_pad_ver(s_chart, GUI_HISTORY_LINE_WIDTH, 0);
    lv_obj_set_style_line_width(s_chart, GUI_HISTORY_LINE_WIDTH, LV_PART_ITEMS);
    lv_obj_set_style_line_rounded(s_chart, true, LV_PART_ITEMS);
    lv_obj_set_style_size(s_chart, 0, 0, LV_PART_INDICATOR);
    lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_div_line_count(s_chart, 0, 0);
    // Values are written in place (see gui_history_refresh()), oldest first
    lv_chart_set_update_mode(s_chart, LV_CHART_UPDATE_MODE_CIRCULAR);
    s_series = lv_chart_add_series(s_chart, lv_color_hex(GUI_COLOR_FOCUS), LV_CHART_AXIS_PRIMARY_Y);

    lv_obj_t *axis = lv_obj_create(s_page);
    lv_obj_remove_style_all(axis);
    lv_obj_add_style(axis, &s_secondary_style, 0);
    lv_obj_set_style_bg_opa(axis, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(axis, lv_color_hex(GUI_COLOR_SECONDARY_TEXT), 0);
    lv_obj_set_size(axis, GUI_HISTORY_CHART_WIDTH, 1);
    lv_obj_set_pos(axis, GUI_PANEL_PADDING, GUI_HISTORY_CHART_Y + GUI_HISTORY_CHART_HEIGHT);

    for (size_t i = 0; i < GUI_HISTORY_LABEL_MAX; i++) {
        s_labels[i] = lv_label_create(s_page);
        lv_obj_add_style(s_labels[i], &s_axis_label_style, 0);
        lv_label_set_text_static(s_labels[i], "");
        lv_obj_set_hidden(s_labels[i], true);
    }

    gui_history_create_selector(s_page);
    gui_history_set_title();
    gui_history_refresh(true);

    s_timer = lv_timer_create(gui_history_timer_cb, gui_history_ms_to_next_minute(), NULL);
}

void gui_counter_history_close(void)
{
    if (s_page == NULL) {
        return;
    }

    lv_async_call_cancel(gui_history_back_async_cb, NULL);
    lv_async_call_cancel(gui_history_confirm_async_cb, NULL);
    if (s_timer != NULL) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }

    s_page = NULL;
    s_span_label = NULL;
    s_stats_label = NULL;
    s_chart = NULL;
    s_series = NULL;
    lv_memzero(s_labels, sizeof(s_labels));
    lv_memzero(s_selector, sizeof(s_selector));
    s_shown_count = 0;
    s_list = NULL;
    s_count = 0;
    s_on_back = NULL;
}

bool gui_counter_history_is_open(void)
{
    return s_page != NULL;
}

void gui_counter_history_menu(void)
{
    if (s_page != NULL && s_history->clear != NULL) {
        gui_action_dialog_show(s_list[s_index].name, s_menu_names, 1, gui_history_action_cb, NULL);
    }
}

size_t gui_counter_history_get_index(void)
{
    return s_index;
}

gui_history_range_t gui_counter_history_get_range(void)
{
    return s_range;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static void gui_history_init_styles(void)
{
    if (s_styles_ready) {
        return;
    }

    lv_style_init(&s_secondary_style);
    lv_style_set_text_color(&s_secondary_style, lv_color_hex(GUI_COLOR_SECONDARY_TEXT));

    // Fixed width, centered under its point: the position needs no text measuring
    lv_style_init(&s_axis_label_style);
    lv_style_set_text_color(&s_axis_label_style, lv_color_hex(GUI_COLOR_SECONDARY_TEXT));
    lv_style_set_width(&s_axis_label_style, GUI_HISTORY_LABEL_WIDTH);
    lv_style_set_text_align(&s_axis_label_style, LV_TEXT_ALIGN_CENTER);
    lv_style_set_y(&s_axis_label_style, GUI_HISTORY_LABEL_Y);

    lv_style_init(&s_range_style);
    lv_style_set_text_color(&s_range_style, lv_color_hex(GUI_COLOR_SECONDARY_TEXT));
    lv_style_set_pad_hor(&s_range_style, GUI_HISTORY_RANGE_PAD_HOR);
    lv_style_set_pad_ver(&s_range_style, GUI_HISTORY_RANGE_PAD_VER);
    lv_style_set_radius(&s_range_style, GUI_COUNTER_RADIUS);

    lv_style_init(&s_range_selected_style);
    lv_style_set_bg_color(&s_range_selected_style, lv_color_hex(GUI_COLOR_FOCUS));
    lv_style_set_bg_opa(&s_range_selected_style, LV_OPA_COVER);
    lv_style_set_text_color(&s_range_selected_style, lv_color_hex(GUI_COLOR_CONTENT_BG));

    s_styles_ready = true;
}

/**
 * @brief Create the range selector row at the bottom; the current range is marked as CHECKED.
 */
static void gui_history_create_selector(lv_obj_t *parent)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), GUI_HISTORY_SELECTOR_HEIGHT);
    lv_obj_align(row, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, false);

    for (size_t i = 0; i < GUI_HISTORY_RANGE_COUNT; i++) {
        lv_obj_t *label = lv_label_create(row);
        lv_obj_add_style(label, &s_range_style, 0);
        lv_obj_add_style(label, &s_range_selected_style, LV_STATE_CHECKED);
        lv_label_set_text_static(label, s_ranges[i].name);
        lv_obj_set_state(label, LV_STATE_CHECKED, i == (size_t)s_range);
        s_selector[i] = label;
    }
}

/**
 * @brief Status bar title "<name> - History"; just the name if that does not fit, or "History" if
 *        not even the name fits (the status bar would wrap it).
 */
static void gui_history_set_title(void)
{
    const char *name = s_list[s_index].name;
    snprintf(s_title, sizeof(s_title), "%s" GUI_HISTORY_TITLE_SUFFIX, name);
    if (!gui_history_title_fits(s_title)) {
        snprintf(s_title, sizeof(s_title), "%s", gui_history_title_fits(name) ? name : GUI_HISTORY_TITLE_SHORT);
    }
    gui_shell_set_title(s_title);
}

static bool gui_history_title_fits(const char *title)
{
    lv_point_t size;
    lv_text_get_size(&size, title, LV_FONT_DEFAULT, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x <= GUI_STATUS_BAR_TITLE_WIDTH;
}

/**
 * @brief Read the history of the counter and range shown and update what changed. The chart is
 *        redrawn only if its data changed (or force, after a range or counter switch).
 */
static void gui_history_refresh(bool force)
{
    int32_t values[GUI_HISTORY_MAX_POINTS];
    time_t first_start = 0;
    size_t count = 0;
    if (s_history->get != NULL) {
        count = s_history->get(s_list[s_index].id, s_range, values, GUI_HISTORY_MAX_POINTS, &first_start);
    }
    count = LV_MIN(count, (size_t)GUI_HISTORY_MAX_POINTS);

    if (!force && count == s_shown_count && first_start == s_first_start
            && memcmp(values, s_values, count * sizeof(values[0])) == 0) {
        return;
    }
    memcpy(s_values, values, count * sizeof(values[0]));
    s_shown_count = count;
    s_first_start = first_start;

    // The history holds the net change per bucket: walk back from the current value to the value
    // at the end of every bucket. Before the history began the value looks unchanged.
    int32_t value = 0;
    (void)gui_counter_get_value(s_list[s_index].id, &value);
    int32_t min = INT32_MAX;
    int32_t max = 0;
    for (size_t i = count; i > 0; i--) {
        int32_t delta = values[i - 1];
        values[i - 1] = LV_MAX(value, 0);
        value -= delta;
        min = LV_MIN(min, values[i - 1]);
        max = LV_MAX(max, values[i - 1]);
    }
    if (count == 0) {
        min = 0;
    }
    int32_t change = count > 0 ? values[count - 1] - LV_MAX(value, 0) : 0;

    // A flat line is drawn in the middle, at 0 at the bottom
    int32_t low = min < max ? min : LV_MAX(min - 1, 0);
    int32_t high = min < max ? max : max + 1;
    lv_chart_set_point_count(s_chart, (uint32_t)LV_MAX(count, (size_t)1));
    lv_chart_set_axis_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, low, high);
    int32_t *points = lv_chart_get_series_y_array(s_chart, s_series);
    for (size_t i = 0; i < LV_MAX(count, (size_t)1); i++) {
        points[i] = i < count ? values[i] : LV_CHART_POINT_NONE;
    }
    lv_chart_refresh(s_chart);

    char stats[GUI_HISTORY_STATS_LEN];
    snprintf(stats, sizeof(stats), "%+ld   Min %ld   Max %ld", (long)change, (long)min, (long)max);
    gui_history_set_label_text(s_stats_label, stats);
    if (force) {
        lv_label_set_text_static(s_span_label, s_ranges[s_range].span);
        for (size_t i = 0; i < GUI_HISTORY_RANGE_COUNT; i++) {
            lv_obj_set_state(s_selector[i], LV_STATE_CHECKED, i == (size_t)s_range);
        }
    }
    gui_history_update_labels(count);
}

/**
 * @brief Place the x-axis labels under their points (the chart spreads the points over its whole
 *        width) and hide the unused ones. Labels that did not change are not touched.
 */
static void gui_history_update_labels(size_t count)
{
    size_t used = 0;
    int32_t width = GUI_HISTORY_CHART_WIDTH - 1;

    for (size_t i = 0; i < count && used < GUI_HISTORY_LABEL_MAX; i++) {
        char text[GUI_HISTORY_LABEL_LEN];
        if (!gui_history_label_text(i, count, text)) {
            continue;
        }

        int32_t center = count > 1 ? width * (int32_t)i / ((int32_t)count - 1) : 0;
        center += GUI_PANEL_PADDING;
        int32_t x = LV_CLAMP(0, center - GUI_HISTORY_LABEL_WIDTH / 2, GUI_SCREEN_WIDTH - GUI_HISTORY_LABEL_WIDTH);

        lv_obj_t *label = s_labels[used++];
        gui_history_set_label_text(label, text);
        lv_obj_set_x(label, x);
        lv_obj_set_hidden(label, false);
    }
    for (; used < GUI_HISTORY_LABEL_MAX; used++) {
        lv_obj_set_hidden(s_labels[used], true);
    }
}

/**
 * @brief Text of the x-axis label under a point.
 * @return false if the point gets no label.
 */
static bool gui_history_label_text(size_t index, size_t count, char *text)
{
    struct tm local;
    time_t t = s_first_start;

    switch (s_range) {
    case GUI_HISTORY_RANGE_HOUR:
        t += (time_t)index * GUI_HISTORY_SECONDS_PER_MINUTE;
        localtime_r(&t, &local);
        if (local.tm_min % GUI_HISTORY_HOUR_LABEL_STEP != 0) {
            return false;
        }
        snprintf(text, GUI_HISTORY_LABEL_LEN, "%d:%02d", local.tm_hour, local.tm_min);
        return true;
    case GUI_HISTORY_RANGE_DAY:
        t += (time_t)index * GUI_HISTORY_SECONDS_PER_HOUR;
        localtime_r(&t, &local);
        if (local.tm_hour % GUI_HISTORY_DAY_LABEL_STEP != 0) {
            return false;
        }
        snprintf(text, GUI_HISTORY_LABEL_LEN, "%d:00", local.tm_hour);
        return true;
    case GUI_HISTORY_RANGE_WEEK:
    case GUI_HISTORY_RANGE_MONTH:
        if (s_range == GUI_HISTORY_RANGE_MONTH && (count - 1 - index) % GUI_HISTORY_MONTH_LABEL_STEP != 0) {
            return false;
        }
        // Days are calendar days: step the date, not 24 hours (summer time changes)
        localtime_r(&t, &local);
        local.tm_mday += (int)index;
        local.tm_hour = 12;
        local.tm_isdst = -1;
        t = mktime(&local);
        localtime_r(&t, &local);
        if (s_range == GUI_HISTORY_RANGE_WEEK) {
            snprintf(text, GUI_HISTORY_LABEL_LEN, "%s", s_weekdays[local.tm_wday]);
        } else {
            snprintf(text, GUI_HISTORY_LABEL_LEN, "%d.%d.", local.tm_mday, local.tm_mon + 1);
        }
        return true;
    case GUI_HISTORY_RANGE_YEAR:
        localtime_r(&t, &local);
        snprintf(text, GUI_HISTORY_LABEL_LEN, "%s", s_months[(local.tm_mon + (int)index) % 12]);
        return true;
    default:
        return false;
    }
}

/**
 * @brief Set a label's text only if it differs: setting it always redraws the label.
 */
static void gui_history_set_label_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

/**
 * @brief Left/Right switch the range, Up/Down the counter, B goes back to the cards. A does nothing.
 */
static void gui_history_key_cb(lv_event_t *e)
{
    switch (lv_event_get_key(e)) {
    case LV_KEY_LEFT:
        if (s_range > 0) {
            s_range--;
            gui_history_refresh(true);
        }
        break;
    case LV_KEY_RIGHT:
        if (s_range + 1 < GUI_HISTORY_RANGE_COUNT) {
            s_range++;
            gui_history_refresh(true);
        }
        break;
    case LV_KEY_UP:
        if (s_index > 0) {
            s_index--;
            gui_history_set_title();
            gui_history_refresh(true);
        }
        break;
    case LV_KEY_DOWN:
        if (s_index + 1 < s_count) {
            s_index++;
            gui_history_set_title();
            gui_history_refresh(true);
        }
        break;
    case LV_KEY_ESC:
        // The owner rebuilds its content, which deletes the object of this event: not from here
        lv_async_call(gui_history_back_async_cb, NULL);
        break;
    default:
        break;
    }
}

/**
 * @brief Once a minute, just after the minute changed: the current bucket may have moved on.
 */
static void gui_history_timer_cb(lv_timer_t *timer)
{
    gui_history_refresh(false);
    lv_timer_set_period(timer, gui_history_ms_to_next_minute());
}

static uint32_t gui_history_ms_to_next_minute(void)
{
    time_t now = time(NULL);
    uint32_t seconds_left = GUI_HISTORY_SECONDS_PER_MINUTE - (uint32_t)(now % GUI_HISTORY_SECONDS_PER_MINUTE);
    return seconds_left * GUI_HISTORY_MS_PER_SECOND + GUI_HISTORY_REFRESH_MARGIN_MS;
}

static void gui_history_back_async_cb(void *user_data)
{
    (void)user_data;
    if (s_page != NULL && s_on_back != NULL) {
        s_on_back(s_index);
    }
}

/**
 * @brief "Clear history" was chosen. The options box is deleted asynchronously, so the
 *        confirmation is opened asynchronously too.
 */
static void gui_history_action_cb(size_t index, void *user_data)
{
    (void)index;
    (void)user_data;
    lv_async_call(gui_history_confirm_async_cb, NULL);
}

static void gui_history_confirm_async_cb(void *user_data)
{
    (void)user_data;
    if (s_page == NULL) {
        return;
    }

    char text[GUI_HISTORY_TEXT_MAX];
    snprintf(text, sizeof(text), "Clear the history of \"%s\"?", s_list[s_index].name);
    gui_confirm_dialog_show(text, gui_history_clear_confirmed_cb, NULL);
}

static void gui_history_clear_confirmed_cb(void *user_data)
{
    (void)user_data;
    if (s_page != NULL && s_history->clear != NULL) {
        s_history->clear(s_list[s_index].id);
        gui_history_refresh(false);
    }
}
