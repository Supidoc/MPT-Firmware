/************************************************************
 * @file    settings.c
 * @brief   Settings screen: date and time, display, battery details and the counter list
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "settings.h"
#include <stdio.h>
#include <string.h>
#include "action_dialog.h"
#include "battery_subjects.h"
#include "clock_widget.h"
#include "confirm_dialog.h"
#include "gui.h"
#include "gui_theme.h"
#include "idle.h"
#include "input_group.h"
#include "modal.h"
#include "option_row.h"
#include "set_time_dialog.h"
#include "text_input_dialog.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_SETTINGS_ITEM_PAD_HOR 8
#define GUI_SETTINGS_ITEM_RADIUS 4
#define GUI_SETTINGS_BATTERY_PERIOD_MS 1000
#define GUI_SETTINGS_NEW_COUNTER_NAME "Counter %u"
#define GUI_SETTINGS_TEXT_MAX 48 /* dialog questions and battery values */
#define GUI_SETTINGS_NO_VALUE "--"
#define GUI_SETTINGS_MINUTES_PER_HOUR 60
#define GUI_SETTINGS_MV_PER_V 1000

/***************************
 *     Private Typedefs     *
 ***************************/

/** Pages of the settings screen. */
typedef enum {
    GUI_SETTINGS_PAGE_ROOT,
    GUI_SETTINGS_PAGE_DISPLAY,
    GUI_SETTINGS_PAGE_BATTERY,
    GUI_SETTINGS_PAGE_COUNTERS,
} gui_settings_page_t;

/** Entries of the root page, in display order. */
typedef enum {
    GUI_SETTINGS_ROOT_DATE_TIME,
    GUI_SETTINGS_ROOT_DISPLAY,
    GUI_SETTINGS_ROOT_BATTERY,
    GUI_SETTINGS_ROOT_COUNTERS,
    GUI_SETTINGS_ROOT_COUNT,
} gui_settings_root_item_t;

/** Actions of the counter action dialog, in button order. */
typedef enum {
    GUI_SETTINGS_ACTION_RENAME,
    GUI_SETTINGS_ACTION_RESET,
    GUI_SETTINGS_ACTION_DELETE,
    GUI_SETTINGS_ACTION_COUNT,
} gui_settings_action_t;

/** Dialog to open once the previous one is gone. */
typedef enum {
    GUI_SETTINGS_DIALOG_NONE,
    GUI_SETTINGS_DIALOG_RENAME,
    GUI_SETTINGS_DIALOG_RESET,
    GUI_SETTINGS_DIALOG_DELETE,
} gui_settings_dialog_t;

/** Values on the battery page, in grid order (two per row). */
typedef enum {
    GUI_BATTERY_FIELD_CHARGE,
    GUI_BATTERY_FIELD_VOLTAGE,
    GUI_BATTERY_FIELD_CURRENT,
    GUI_BATTERY_FIELD_POWER,
    GUI_BATTERY_FIELD_TEMPERATURE,
    GUI_BATTERY_FIELD_HEALTH,
    GUI_BATTERY_FIELD_CAPACITY,
    GUI_BATTERY_FIELD_TIME,
    GUI_BATTERY_FIELD_COUNT,
} gui_battery_field_t;

/**
 * @brief Root page entry.
 */
typedef struct {
    const char *text;
    gui_settings_page_t page; /**< Page it opens; unused for "Date & time", which opens a dialog. */
} gui_settings_root_entry_t;

/**
 * @brief Page switch requested from an event, carried out by gui_settings_page_async_cb().
 */
typedef struct {
    bool pending;
    bool exit;                /**< Close the settings screen instead of showing a page. */
    gui_settings_page_t page;
    size_t focus;             /**< Index of the entry to focus. */
} gui_settings_request_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_settings_request_page(gui_settings_page_t page, size_t focus);
static void gui_settings_request_exit(void);
static void gui_settings_page_async_cb(void *user_data);
static void gui_settings_show_page(gui_settings_page_t page, size_t focus);
static void gui_settings_back(void);
static void gui_settings_init_styles(void);
static lv_obj_t *gui_settings_create_list(void);
static lv_obj_t *gui_settings_add_item(lv_obj_t *list, const char *text, const char *value, lv_event_cb_t clicked_cb, uintptr_t index);
static void gui_settings_focus_index(size_t index);
static void gui_settings_build_root(void);
static void gui_settings_build_display(void);
static void gui_settings_build_battery(void);
static void gui_settings_build_counters(void);
static void gui_settings_refresh_battery(void);
static void gui_settings_set_label(lv_obj_t *label, const char *text);
static void gui_settings_root_clicked_cb(lv_event_t *e);
static void gui_settings_counter_clicked_cb(lv_event_t *e);
static void gui_settings_add_clicked_cb(lv_event_t *e);
static void gui_settings_item_key_cb(lv_event_t *e);
static void gui_settings_item_focused_cb(lv_event_t *e);
static void gui_settings_back_key_cb(lv_event_t *e);
static void gui_settings_brightness_cb(int32_t value, void *user_data);
static void gui_settings_dim_cb(int32_t value, void *user_data);
static void gui_settings_off_cb(int32_t value, void *user_data);
static void gui_settings_battery_timer_cb(lv_timer_t *timer);
static void gui_settings_time_saved_cb(void *user_data);
static void gui_settings_counter_action_cb(size_t index, void *user_data);
static void gui_settings_open_dialog(gui_settings_dialog_t dialog);
static void gui_settings_dialog_async_cb(void *user_data);
static void gui_settings_renamed_cb(const char *text, void *user_data);
static void gui_settings_reset_confirmed_cb(void *user_data);
static void gui_settings_delete_confirmed_cb(void *user_data);
static void gui_settings_counters_changed(size_t focus);

/*****************************
 *     Private Variables     *
 *****************************/

static const gui_settings_root_entry_t s_root_entries[GUI_SETTINGS_ROOT_COUNT] = {
    [GUI_SETTINGS_ROOT_DATE_TIME] = { LV_SYMBOL_EDIT "  Date & time", GUI_SETTINGS_PAGE_ROOT },
    [GUI_SETTINGS_ROOT_DISPLAY]   = { LV_SYMBOL_IMAGE "  Display", GUI_SETTINGS_PAGE_DISPLAY },
    [GUI_SETTINGS_ROOT_BATTERY]   = { LV_SYMBOL_BATTERY_FULL "  Battery", GUI_SETTINGS_PAGE_BATTERY },
    [GUI_SETTINGS_ROOT_COUNTERS]  = { LV_SYMBOL_LIST "  Counters", GUI_SETTINGS_PAGE_COUNTERS },
};

static const char *const s_page_titles[] = {
    [GUI_SETTINGS_PAGE_ROOT]     = LV_SYMBOL_SETTINGS " Settings",
    [GUI_SETTINGS_PAGE_DISPLAY]  = LV_SYMBOL_SETTINGS " Settings  " LV_SYMBOL_RIGHT "  Display",
    [GUI_SETTINGS_PAGE_BATTERY]  = LV_SYMBOL_SETTINGS " Settings  " LV_SYMBOL_RIGHT "  Battery",
    [GUI_SETTINGS_PAGE_COUNTERS] = LV_SYMBOL_SETTINGS " Settings  " LV_SYMBOL_RIGHT "  Counters",
};

static const gui_option_t s_brightness_options[] = {
    { "10 %", 10 }, { "20 %", 20 }, { "30 %", 30 }, { "40 %", 40 }, { "50 %", 50 },
    { "60 %", 60 }, { "70 %", 70 }, { "80 %", 80 }, { "90 %", 90 }, { "100 %", 100 },
};

static const gui_option_t s_dim_options[] = {
    { "Off", 0 }, { "15 s", 15 }, { "30 s", 30 }, { "1 min", 60 }, { "2 min", 120 }, { "5 min", 300 },
};

static const gui_option_t s_off_options[] = {
    { "Off", 0 }, { "1 min", 60 }, { "2 min", 120 }, { "5 min", 300 }, { "10 min", 600 },
};

static const char *const s_battery_names[GUI_BATTERY_FIELD_COUNT] = {
    [GUI_BATTERY_FIELD_CHARGE]      = "Charge",
    [GUI_BATTERY_FIELD_VOLTAGE]     = "Voltage",
    [GUI_BATTERY_FIELD_CURRENT]     = "Current",
    [GUI_BATTERY_FIELD_POWER]       = "Power",
    [GUI_BATTERY_FIELD_TEMPERATURE] = "Temp.",
    [GUI_BATTERY_FIELD_HEALTH]      = "Health",
    [GUI_BATTERY_FIELD_CAPACITY]    = "Capacity",
    [GUI_BATTERY_FIELD_TIME]        = "Time left",
};

static const char *const s_counter_actions[GUI_SETTINGS_ACTION_COUNT] = {
    [GUI_SETTINGS_ACTION_RENAME] = "Rename",
    [GUI_SETTINGS_ACTION_RESET]  = "Reset",
    [GUI_SETTINGS_ACTION_DELETE] = "Delete",
};

static const gui_clock_service_t *s_clock = NULL;
static lv_obj_t *s_screen = NULL;      /**< Settings screen, or NULL while closed. */
static lv_obj_t *s_main_screen = NULL; /**< Screen to return to. */
static lv_obj_t *s_title = NULL;
static lv_obj_t *s_content = NULL;     /**< Holds the current page. */
static lv_group_t *s_group = NULL;
static gui_settings_page_t s_page = GUI_SETTINGS_PAGE_ROOT;
static gui_settings_request_t s_request;
static lv_timer_t *s_battery_timer = NULL;
static lv_obj_t *s_battery_names_labels[GUI_BATTERY_FIELD_COUNT];
static lv_obj_t *s_battery_values[GUI_BATTERY_FIELD_COUNT];

/** Counter list as shown on the counters page. */
static gui_counter_info_t s_counters[GUI_COUNTER_MAX];
static size_t s_counter_count = 0;
static size_t s_selected = 0; /**< Index into s_counters of the counter the dialogs act on. */
static gui_settings_dialog_t s_pending_dialog = GUI_SETTINGS_DIALOG_NONE;

/** List entry styles, shared by all entries: local styles would cost LVGL heap per entry. */
static lv_style_t s_item_style;
static lv_style_t s_item_focused_style;
static lv_style_t s_item_disabled_style;
static bool s_styles_ready = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_settings_open(const gui_clock_service_t *clock)
{
    if (s_screen != NULL) {
        return;
    }

    s_clock = clock;
    s_main_screen = lv_screen_active();
    s_group = lv_group_create();
    lv_group_set_wrap(s_group, true);

    s_screen = lv_obj_create(NULL);
    lv_obj_set_scrollable(s_screen, false);

    // Title bar styled like the main screen's status bar
    lv_obj_t *bar = lv_obj_create(s_screen);
    lv_obj_set_size(bar, LV_PCT(100), GUI_SETTINGS_TITLE_HEIGHT);
    lv_obj_set_style_pad_ver(bar, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_scrollable(bar, false);

    s_title = lv_label_create(bar);
    lv_obj_align(s_title, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *hint = lv_label_create(bar);
    lv_label_set_text_static(hint, "Esc: back");
    lv_obj_set_style_text_color(hint, lv_color_hex(GUI_COLOR_SECONDARY_TEXT), 0);
    lv_obj_align(hint, LV_ALIGN_RIGHT_MID, 0, 0);

    s_content = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_content);
    lv_obj_set_size(s_content, LV_PCT(100), lv_obj_get_height(s_screen) - GUI_SETTINGS_TITLE_HEIGHT);
    lv_obj_align(s_content, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(s_content, lv_color_hex(GUI_COLOR_CONTENT_BG), 0);
    lv_obj_set_style_bg_opa(s_content, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(s_content, false);

    gui_settings_show_page(GUI_SETTINGS_PAGE_ROOT, 0);

    lv_screen_load(s_screen);
    gui_input_set_group(s_group);
}

void gui_settings_close(void)
{
    if (s_screen == NULL) {
        return;
    }

    // A dialog keeps the settings group to restore, so it must not outlive it
    if (!gui_modal_cancel_open()) {
        return;
    }

    lv_async_call_cancel(gui_settings_page_async_cb, NULL);
    lv_async_call_cancel(gui_settings_dialog_async_cb, NULL);
    s_request.pending = false;
    s_pending_dialog = GUI_SETTINGS_DIALOG_NONE;
    if (s_battery_timer != NULL) {
        lv_timer_delete(s_battery_timer);
        s_battery_timer = NULL;
    }

    gui_input_set_group(gui_get_input_group());
    lv_screen_load(s_main_screen);

    // Emptying the group first keeps the deletion from moving the focus through every widget
    lv_group_remove_all_objs(s_group);
    lv_obj_delete(s_screen);
    lv_group_delete(s_group);
    s_screen = NULL;
    s_title = NULL;
    s_content = NULL;
    s_group = NULL;

    gui_rebuild_counters();
}

bool gui_settings_is_open(void)
{
    return s_screen != NULL;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Show a page once the current event is processed: its widgets, possibly the focused one,
 *        are deleted, which must not happen while LVGL is still delivering the key to them.
 */
static void gui_settings_request_page(gui_settings_page_t page, size_t focus)
{
    s_request.exit = false;
    s_request.page = page;
    s_request.focus = focus;
    if (!s_request.pending) {
        s_request.pending = true;
        lv_async_call(gui_settings_page_async_cb, NULL);
    }
}

/**
 * @brief Close the settings screen once the current event is processed.
 */
static void gui_settings_request_exit(void)
{
    s_request.exit = true;
    if (!s_request.pending) {
        s_request.pending = true;
        lv_async_call(gui_settings_page_async_cb, NULL);
    }
}

static void gui_settings_page_async_cb(void *user_data)
{
    (void)user_data;

    if (s_screen == NULL || !s_request.pending) {
        return;
    }
    s_request.pending = false;

    if (s_request.exit) {
        gui_settings_close();
    } else {
        gui_settings_show_page(s_request.page, s_request.focus);
    }
}

/**
 * @brief Replace the content with a page and focus its entry at index focus (clamped).
 */
static void gui_settings_show_page(gui_settings_page_t page, size_t focus)
{
    if (s_battery_timer != NULL) {
        lv_timer_delete(s_battery_timer);
        s_battery_timer = NULL;
    }

    // Emptying the group first keeps the deletion from moving the focus through every widget
    lv_group_remove_all_objs(s_group);
    lv_obj_clean(s_content);

    s_page = page;
    lv_label_set_text_static(s_title, s_page_titles[page]);

    switch (page) {
    case GUI_SETTINGS_PAGE_ROOT:
        gui_settings_build_root();
        break;
    case GUI_SETTINGS_PAGE_DISPLAY:
        gui_settings_build_display();
        break;
    case GUI_SETTINGS_PAGE_BATTERY:
        gui_settings_build_battery();
        break;
    case GUI_SETTINGS_PAGE_COUNTERS:
        gui_settings_build_counters();
        break;
    }

    gui_settings_focus_index(focus);
}

/**
 * @brief Esc: from a page back to the root page (on the entry that opened it), from the root
 *        page back to the main screen.
 */
static void gui_settings_back(void)
{
    switch (s_page) {
    case GUI_SETTINGS_PAGE_ROOT:
        gui_settings_request_exit();
        break;
    case GUI_SETTINGS_PAGE_DISPLAY:
        gui_settings_request_page(GUI_SETTINGS_PAGE_ROOT, GUI_SETTINGS_ROOT_DISPLAY);
        break;
    case GUI_SETTINGS_PAGE_BATTERY:
        gui_settings_request_page(GUI_SETTINGS_PAGE_ROOT, GUI_SETTINGS_ROOT_BATTERY);
        break;
    case GUI_SETTINGS_PAGE_COUNTERS:
        gui_settings_request_page(GUI_SETTINGS_PAGE_ROOT, GUI_SETTINGS_ROOT_COUNTERS);
        break;
    }
}

static void gui_settings_init_styles(void)
{
    if (s_styles_ready) {
        return;
    }

    lv_style_init(&s_item_style);
    lv_style_set_width(&s_item_style, LV_PCT(100));
    lv_style_set_height(&s_item_style, GUI_SETTINGS_ITEM_HEIGHT);
    lv_style_set_pad_hor(&s_item_style, GUI_SETTINGS_ITEM_PAD_HOR);
    lv_style_set_radius(&s_item_style, GUI_SETTINGS_ITEM_RADIUS);
    lv_style_set_bg_color(&s_item_style, lv_color_hex(GUI_COLOR_FOCUS));

    lv_style_init(&s_item_focused_style);
    lv_style_set_bg_opa(&s_item_focused_style, LV_OPA_COVER);

    lv_style_init(&s_item_disabled_style);
    lv_style_set_text_color(&s_item_disabled_style, lv_color_hex(GUI_COLOR_SECONDARY_TEXT));

    s_styles_ready = true;
}

/**
 * @brief Create a vertically scrolling list filling the content area. Without theme styles, so
 *        neither the list nor its scrollbar has transitions that would redraw it repeatedly.
 */
static lv_obj_t *gui_settings_create_list(void)
{
    lv_obj_t *list = lv_obj_create(s_content);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_pad_all(list, GUI_SETTINGS_PAD, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(list, GUI_SETTINGS_SCROLLBAR_WIDTH, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(list, 0, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(list, lv_color_hex(GUI_COLOR_SECONDARY_TEXT), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_SCROLLBAR);
    return list;
}

/**
 * @brief Add a focusable list entry: text on the left, an optional value on the right.
 * @param list       List from gui_settings_create_list().
 * @param text       Entry text; copied.
 * @param value      Text on the right; copied; may be NULL.
 * @param clicked_cb Called on Enter with index as user data; NULL for a disabled entry, which
 *                   is not added to the focus group.
 * @param index      User data for clicked_cb.
 */
static lv_obj_t *gui_settings_add_item(lv_obj_t *list, const char *text, const char *value, lv_event_cb_t clicked_cb, uintptr_t index)
{
    gui_settings_init_styles();

    lv_obj_t *item = lv_obj_create(list);
    lv_obj_remove_style_all(item);
    lv_obj_add_style(item, &s_item_style, 0);
    lv_obj_add_style(item, &s_item_focused_style, LV_STATE_FOCUSED);
    lv_obj_add_style(item, &s_item_disabled_style, LV_STATE_DISABLED);
    lv_obj_set_scrollable(item, false);
    // LVGL's own scroll-on-focus animates, which redraws the list every frame on the slow SPI display
    lv_obj_set_scroll_on_focus(item, false);

    lv_obj_t *label = lv_label_create(item);
    lv_label_set_text(label, text);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);

    if (value != NULL) {
        lv_obj_t *value_label = lv_label_create(item);
        lv_label_set_text(value_label, value);
        lv_obj_align(value_label, LV_ALIGN_RIGHT_MID, 0, 0);
    }

    if (clicked_cb == NULL) {
        lv_obj_add_state(item, LV_STATE_DISABLED);
        return item;
    }

    lv_obj_add_event_cb(item, clicked_cb, LV_EVENT_CLICKED, (void *)index);
    lv_obj_add_event_cb(item, gui_settings_item_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(item, gui_settings_item_focused_cb, LV_EVENT_FOCUSED, NULL);
    lv_group_add_obj(s_group, item);
    return item;
}

/**
 * @brief Focus the group's widget at index (the last one if index is past the end).
 */
static void gui_settings_focus_index(size_t index)
{
    uint32_t count = lv_group_get_obj_count(s_group);
    if (count == 0) {
        return;
    }
    if (index >= count) {
        index = count - 1;
    }
    lv_obj_t *obj = lv_group_get_obj_by_index(s_group, (uint32_t)index);
    lv_group_focus_obj(obj);
    // Also if it was focused already (adding the first widget focuses it without the event)
    lv_obj_scroll_to_view(obj, LV_ANIM_OFF);
}

static void gui_settings_build_root(void)
{
    lv_obj_t *list = gui_settings_create_list();
    for (size_t i = 0; i < GUI_SETTINGS_ROOT_COUNT; i++) {
        gui_settings_add_item(list, s_root_entries[i].text, LV_SYMBOL_RIGHT, gui_settings_root_clicked_cb, i);
    }
}

/**
 * @brief Display page: brightness and the two idle timeouts, applied and saved on every change.
 */
static void gui_settings_build_display(void)
{
    gui_idle_config_t config;
    gui_idle_get_config(&config);

    lv_obj_t *page = lv_obj_create(s_content);
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_pad_all(page, GUI_SETTINGS_PAD, 0);
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(page, false);

    lv_obj_t *rows[] = {
        gui_option_row_create(page, s_group, "Brightness", s_brightness_options,
                              sizeof(s_brightness_options) / sizeof(s_brightness_options[0]),
                              config.brightness, gui_settings_brightness_cb, NULL),
        gui_option_row_create(page, s_group, "Dim after", s_dim_options,
                              sizeof(s_dim_options) / sizeof(s_dim_options[0]),
                              (int32_t)config.dim_s, gui_settings_dim_cb, NULL),
        gui_option_row_create(page, s_group, "Screen off after", s_off_options,
                              sizeof(s_off_options) / sizeof(s_off_options[0]),
                              (int32_t)config.off_s, gui_settings_off_cb, NULL),
    };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        if (rows[i] != NULL) {
            lv_obj_add_event_cb(rows[i], gui_settings_back_key_cb, LV_EVENT_KEY, NULL);
        }
    }
}

/**
 * @brief Battery page: a grid of name/value pairs, two per row, refreshed every second.
 *        The grid itself takes the focus so that Esc reaches the page.
 */
static void gui_settings_build_battery(void)
{
    static const int32_t columns[] = {
        GUI_BATTERY_NAME_WIDTH, LV_GRID_FR(1), GUI_BATTERY_NAME_WIDTH, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
    };
    static const int32_t rows[] = {
        GUI_BATTERY_ROW_HEIGHT, GUI_BATTERY_ROW_HEIGHT, GUI_BATTERY_ROW_HEIGHT, GUI_BATTERY_ROW_HEIGHT, LV_GRID_TEMPLATE_LAST
    };

    lv_obj_t *grid = lv_obj_create(s_content);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_pad_hor(grid, GUI_SETTINGS_ITEM_PAD_HOR, 0);
    lv_obj_set_style_pad_ver(grid, GUI_SETTINGS_PAD, 0);
    lv_obj_set_grid_dsc_array(grid, columns, rows);
    lv_obj_set_grid_align(grid, LV_GRID_ALIGN_START, LV_GRID_ALIGN_SPACE_EVENLY);
    lv_obj_set_scrollable(grid, false);
    lv_obj_add_event_cb(grid, gui_settings_back_key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(s_group, grid);

    for (size_t i = 0; i < GUI_BATTERY_FIELD_COUNT; i++) {
        int32_t col = (int32_t)(i % 2) * 2;
        int32_t row = (int32_t)(i / 2);

        lv_obj_t *name = lv_label_create(grid);
        lv_label_set_text_static(name, s_battery_names[i]);
        lv_obj_set_style_text_color(name, lv_color_hex(GUI_COLOR_SECONDARY_TEXT), 0);
        lv_obj_set_grid_cell(name, LV_GRID_ALIGN_START, col, 1, LV_GRID_ALIGN_CENTER, row, 1);
        s_battery_names_labels[i] = name;

        lv_obj_t *value = lv_label_create(grid);
        lv_obj_set_style_text_font(value, &lv_font_montserrat_14, 0);
        lv_label_set_text_static(value, GUI_SETTINGS_NO_VALUE);
        lv_obj_set_grid_cell(value, LV_GRID_ALIGN_START, col + 1, 1, LV_GRID_ALIGN_CENTER, row, 1);
        s_battery_values[i] = value;
    }

    gui_settings_refresh_battery();
    s_battery_timer = lv_timer_create(gui_settings_battery_timer_cb, GUI_SETTINGS_BATTERY_PERIOD_MS, NULL);
}

/**
 * @brief Counters page: one entry per counter with its value, then "+ Add counter".
 */
static void gui_settings_build_counters(void)
{
    const gui_counter_store_t *store = gui_get_counter_store();
    s_counter_count = store->list != NULL ? store->list(s_counters, GUI_COUNTER_MAX) : 0;

    lv_obj_t *list = gui_settings_create_list();
    for (size_t i = 0; i < s_counter_count; i++) {
        int32_t value = 0;
        gui_get_counter_value(s_counters[i].id, &value);

        char value_text[12];
        snprintf(value_text, sizeof(value_text), "%" LV_PRId32, value);
        gui_settings_add_item(list, s_counters[i].name, value_text, gui_settings_counter_clicked_cb, i);
    }

    if (s_counter_count < GUI_COUNTER_MAX && store->add != NULL) {
        gui_settings_add_item(list, LV_SYMBOL_PLUS "  Add counter", NULL, gui_settings_add_clicked_cb, 0);
    } else {
        gui_settings_add_item(list, LV_SYMBOL_PLUS "  Add counter (max. 8)", NULL, NULL, 0);
    }
}

/**
 * @brief Fill the battery page from the latest measurement.
 */
static void gui_settings_refresh_battery(void)
{
    gui_battery_details_t d;
    char text[GUI_SETTINGS_TEXT_MAX];

    if (!gui_battery_get_details(&d)) {
        for (size_t i = 0; i < GUI_BATTERY_FIELD_COUNT; i++) {
            gui_settings_set_label(s_battery_values[i], GUI_SETTINGS_NO_VALUE);
        }
        return;
    }

    snprintf(text, sizeof(text), "%" LV_PRId32 " %%", d.state_of_charge_percent);
    gui_settings_set_label(s_battery_values[GUI_BATTERY_FIELD_CHARGE], text);

    snprintf(text, sizeof(text), "%" LV_PRId32 ".%03" LV_PRId32 " V",
             d.voltage_mv / GUI_SETTINGS_MV_PER_V, d.voltage_mv % GUI_SETTINGS_MV_PER_V);
    gui_settings_set_label(s_battery_values[GUI_BATTERY_FIELD_VOLTAGE], text);

    snprintf(text, sizeof(text), "%+" LV_PRId32 " mA", d.current_ma);
    gui_settings_set_label(s_battery_values[GUI_BATTERY_FIELD_CURRENT], text);

    if (d.power_valid) {
        snprintf(text, sizeof(text), "%+" LV_PRId32 " mW", d.power_mw);
    } else {
        strcpy(text, GUI_SETTINGS_NO_VALUE);
    }
    gui_settings_set_label(s_battery_values[GUI_BATTERY_FIELD_POWER], text);

    if (d.temperature_valid) {
        int32_t abs_dc = d.temperature_dc < 0 ? -d.temperature_dc : d.temperature_dc;
        snprintf(text, sizeof(text), "%s%" LV_PRId32 ".%" LV_PRId32 " \xC2\xB0" "C",
                 d.temperature_dc < 0 ? "-" : "", abs_dc / 10, abs_dc % 10);
    } else {
        strcpy(text, GUI_SETTINGS_NO_VALUE);
    }
    gui_settings_set_label(s_battery_values[GUI_BATTERY_FIELD_TEMPERATURE], text);

    if (d.state_of_health_valid) {
        snprintf(text, sizeof(text), "%" LV_PRId32 " %%", d.state_of_health_percent);
    } else {
        strcpy(text, GUI_SETTINGS_NO_VALUE);
    }
    gui_settings_set_label(s_battery_values[GUI_BATTERY_FIELD_HEALTH], text);

    snprintf(text, sizeof(text), "%" LV_PRId32 " / %" LV_PRId32 " mAh", d.remaining_capacity_mah, d.full_charge_capacity_mah);
    gui_settings_set_label(s_battery_values[GUI_BATTERY_FIELD_CAPACITY], text);

    const char *time_name = "Time left";
    bool time_valid = false;
    int32_t minutes = 0;
    if (d.is_charging) {
        time_name = "To full";
        time_valid = d.time_to_full_valid;
        minutes = d.time_to_full_minutes;
    } else if (d.time_to_empty_valid) {
        time_name = "To empty";
        time_valid = true;
        minutes = d.time_to_empty_minutes;
    }
    if (time_valid) {
        snprintf(text, sizeof(text), "%" LV_PRId32 ":%02" LV_PRId32 " h",
                 minutes / GUI_SETTINGS_MINUTES_PER_HOUR, minutes % GUI_SETTINGS_MINUTES_PER_HOUR);
    } else {
        strcpy(text, GUI_SETTINGS_NO_VALUE);
    }
    gui_settings_set_label(s_battery_names_labels[GUI_BATTERY_FIELD_TIME], time_name);
    gui_settings_set_label(s_battery_values[GUI_BATTERY_FIELD_TIME], text);
}

/**
 * @brief Set a label's text only if it differs, so unchanged values are not redrawn.
 */
static void gui_settings_set_label(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void gui_settings_root_clicked_cb(lv_event_t *e)
{
    size_t index = (size_t)(uintptr_t)lv_event_get_user_data(e);

    if (index == GUI_SETTINGS_ROOT_DATE_TIME) {
        gui_set_time_dialog_show(s_clock, gui_settings_time_saved_cb, NULL, false);
    } else if (index < GUI_SETTINGS_ROOT_COUNT) {
        gui_settings_request_page(s_root_entries[index].page, 0);
    }
}

/**
 * @brief Enter on a counter: ask what to do with it.
 */
static void gui_settings_counter_clicked_cb(lv_event_t *e)
{
    size_t index = (size_t)(uintptr_t)lv_event_get_user_data(e);
    if (index >= s_counter_count) {
        return;
    }

    s_selected = index;
    gui_action_dialog_show(s_counters[index].name, s_counter_actions, GUI_SETTINGS_ACTION_COUNT,
                           gui_settings_counter_action_cb, NULL);
}

/**
 * @brief Enter on "+ Add counter": append "Counter N" with the lowest unused N, then rename it.
 */
static void gui_settings_add_clicked_cb(lv_event_t *e)
{
    (void)e;

    const gui_counter_store_t *store = gui_get_counter_store();
    char name[GUI_COUNTER_NAME_MAX + 1];

    // With at most GUI_COUNTER_MAX - 1 counters, one of 1..GUI_COUNTER_MAX is free
    for (unsigned n = 1; n <= GUI_COUNTER_MAX; n++) {
        snprintf(name, sizeof(name), GUI_SETTINGS_NEW_COUNTER_NAME, n);
        bool used = false;
        for (size_t i = 0; i < s_counter_count && !used; i++) {
            used = strcmp(s_counters[i].name, name) == 0;
        }
        if (!used) {
            break;
        }
    }

    uint8_t id = 0;
    if (store->add == NULL || !store->add(name, &id)) {
        return;
    }

    // The new counter is the last one of the list
    gui_settings_counters_changed(s_counter_count);
    s_selected = s_counter_count; // index once the page is rebuilt from the store
    s_counters[s_selected].id = id;
    strcpy(s_counters[s_selected].name, name);
    gui_settings_open_dialog(GUI_SETTINGS_DIALOG_RENAME);
}

/**
 * @brief Up/Down move between the entries, Esc goes back.
 */
static void gui_settings_item_key_cb(lv_event_t *e)
{
    switch (lv_event_get_key(e)) {
    case LV_KEY_UP:
        lv_group_focus_prev(s_group);
        break;
    case LV_KEY_DOWN:
        lv_group_focus_next(s_group);
        break;
    case LV_KEY_ESC:
        gui_settings_back();
        break;
    default:
        break;
    }
}

/**
 * @brief Scroll the list without animation so the focused entry is fully visible.
 */
static void gui_settings_item_focused_cb(lv_event_t *e)
{
    lv_obj_scroll_to_view(lv_event_get_target_obj(e), LV_ANIM_OFF);
}

/**
 * @brief Esc goes back; for widgets that handle the other keys themselves.
 */
static void gui_settings_back_key_cb(lv_event_t *e)
{
    if (lv_event_get_key(e) == LV_KEY_ESC) {
        gui_settings_back();
    }
}

static void gui_settings_brightness_cb(int32_t value, void *user_data)
{
    (void)user_data;
    gui_idle_config_t config;
    gui_idle_get_config(&config);
    config.brightness = (uint8_t)value;
    gui_idle_set_config(&config);
}

static void gui_settings_dim_cb(int32_t value, void *user_data)
{
    (void)user_data;
    gui_idle_config_t config;
    gui_idle_get_config(&config);
    config.dim_s = (uint32_t)value;
    gui_idle_set_config(&config);
}

static void gui_settings_off_cb(int32_t value, void *user_data)
{
    (void)user_data;
    gui_idle_config_t config;
    gui_idle_get_config(&config);
    config.off_s = (uint32_t)value;
    gui_idle_set_config(&config);
}

static void gui_settings_battery_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    gui_settings_refresh_battery();
}

static void gui_settings_time_saved_cb(void *user_data)
{
    (void)user_data;
    gui_clock_widget_refresh();
}

/**
 * @brief An action was chosen for the selected counter. The action dialog is closed but its box
 *        is deleted asynchronously, so the next dialog is opened asynchronously too.
 */
static void gui_settings_counter_action_cb(size_t index, void *user_data)
{
    (void)user_data;

    switch ((gui_settings_action_t)index) {
    case GUI_SETTINGS_ACTION_RENAME:
        gui_settings_open_dialog(GUI_SETTINGS_DIALOG_RENAME);
        break;
    case GUI_SETTINGS_ACTION_RESET:
        gui_settings_open_dialog(GUI_SETTINGS_DIALOG_RESET);
        break;
    case GUI_SETTINGS_ACTION_DELETE:
        gui_settings_open_dialog(GUI_SETTINGS_DIALOG_DELETE);
        break;
    default:
        break;
    }
}

static void gui_settings_open_dialog(gui_settings_dialog_t dialog)
{
    s_pending_dialog = dialog;
    lv_async_call(gui_settings_dialog_async_cb, NULL);
}

static void gui_settings_dialog_async_cb(void *user_data)
{
    (void)user_data;

    gui_settings_dialog_t dialog = s_pending_dialog;
    s_pending_dialog = GUI_SETTINGS_DIALOG_NONE;
    if (s_screen == NULL || s_selected >= GUI_COUNTER_MAX) {
        return;
    }

    const char *name = s_counters[s_selected].name;
    char text[GUI_SETTINGS_TEXT_MAX];

    switch (dialog) {
    case GUI_SETTINGS_DIALOG_RENAME:
        gui_text_input_show("Counter name", name, GUI_COUNTER_NAME_MAX, gui_settings_renamed_cb, NULL);
        break;
    case GUI_SETTINGS_DIALOG_RESET:
        snprintf(text, sizeof(text), "Reset \"%s\" to 0?", name);
        gui_confirm_dialog_show(text, gui_settings_reset_confirmed_cb, NULL);
        break;
    case GUI_SETTINGS_DIALOG_DELETE:
        snprintf(text, sizeof(text), "Delete \"%s\"?", name);
        gui_confirm_dialog_show(text, gui_settings_delete_confirmed_cb, NULL);
        break;
    case GUI_SETTINGS_DIALOG_NONE:
        break;
    }
}

static void gui_settings_renamed_cb(const char *text, void *user_data)
{
    (void)user_data;
    const gui_counter_store_t *store = gui_get_counter_store();
    if (store->rename != NULL) {
        store->rename(s_counters[s_selected].id, text);
    }
    gui_settings_counters_changed(s_selected);
}

static void gui_settings_reset_confirmed_cb(void *user_data)
{
    (void)user_data;
    uint8_t id = s_counters[s_selected].id;
    const gui_counter_store_t *store = gui_get_counter_store();

    // Normally the card's value is set (and saved by it); a counter without a card is saved directly
    if (!gui_set_counter_value(id, 0) && store->save != NULL) {
        store->save(id, 0);
    }
    gui_settings_counters_changed(s_selected);
}

static void gui_settings_delete_confirmed_cb(void *user_data)
{
    (void)user_data;
    const gui_counter_store_t *store = gui_get_counter_store();
    if (store->remove != NULL) {
        store->remove(s_counters[s_selected].id);
    }
    // The entry below moves up into the deleted one's place
    gui_settings_counters_changed(s_selected);
}

/**
 * @brief The counter list or a value changed: update the main screen's cards right away (so
 *        values stay attached to the right counters) and rebuild the counters page.
 * @param focus Index of the entry to focus on the rebuilt page.
 */
static void gui_settings_counters_changed(size_t focus)
{
    gui_rebuild_counters();
    gui_settings_request_page(GUI_SETTINGS_PAGE_COUNTERS, focus);
}
