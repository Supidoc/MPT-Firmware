/************************************************************
 * @file    gui.c
 * @brief   Main screen: status bar plus counter widgets
 * @author  dg
 * @date    02 Oct 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "gui.h"
#include "lvgl.h"
#include "battery_subjects.h"
#include "clock_widget.h"
#include "confirm_dialog.h"
#include "gui_theme.h"
#include "idle.h"
#include "status_bar.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_COUNTER_COUNT 3
#define GUI_DIALOG_TEXT_LEN 48

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief State of one counter widget.
 */
typedef struct {
    size_t index;
    const char *name;
    lv_subject_t *subject;
} gui_counter_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_create_counter(lv_obj_t *parent, gui_counter_t *counter);
static lv_obj_t *gui_create_counter_button(lv_obj_t *parent, const char *text, lv_align_t align, lv_event_cb_t clicked_cb, gui_counter_t *counter);
static void gui_counter_increment_cb(lv_event_t *e);
static void gui_counter_decrement_cb(lv_event_t *e);
static void gui_counter_reset_clicked_cb(lv_event_t *e);
static void gui_counter_reset_confirmed_cb(void *user_data);
static void gui_counter_changed_cb(lv_observer_t *observer, lv_subject_t *subject);
static void gui_ask_for_time_cb(void *user_data);
#ifdef LVGL_LIVE_PREVIEW
void lvgl_live_preview_init(void);
#endif

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/
static lv_group_t *s_input_group = NULL;
static const gui_counter_store_t *s_store = NULL;
static const gui_clock_service_t *s_clock = NULL;
static gui_counter_t s_counters[GUI_COUNTER_COUNT] = {
    { .index = 0, .name = "Counter 1" },
    { .index = 1, .name = "Counter 2" },
    { .index = 2, .name = "Counter 3" },
};

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_init(const gui_services_t *services)
{
    s_store = services != NULL ? &services->counter_store : NULL;
    s_clock = services != NULL ? &services->clock : NULL;

    gui_battery_subjects_init();

    s_input_group = lv_group_create();
    lv_group_set_wrap(s_input_group, true);

    // The clock widget is added to the group first, so Prev from Counter 1 "-" reaches it
    lv_obj_t *content = gui_status_bar_create(lv_screen_active(), s_clock, s_input_group);
    if (content == NULL) {
        return;
    }

    lv_obj_set_style_bg_color(content, lv_color_hex(GUI_COLOR_CONTENT_BG), 0);
    lv_obj_set_style_bg_opa(content, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(content, 0, 0);

    lv_obj_t *panel = lv_obj_create(content);
    lv_obj_set_size(panel, GUI_COUNTER_PANEL_WIDTH, GUI_COUNTER_PANEL_HEIGHT);
    lv_obj_align(panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(panel, GUI_PANEL_PADDING, 0);
    lv_obj_set_style_pad_ver(panel, GUI_COUNTER_PANEL_PAD_VER, 0);
    lv_obj_set_scrollable(panel, false);

    for (size_t i = 0; i < GUI_COUNTER_COUNT; i++) {
        gui_create_counter(panel, &s_counters[i]);
    }

    // A clock that lost its time (e.g. battery removed) asks for it once. Deferred so that the
    // keypads, attached to the input group after this returns, get redirected to the dialog.
    if (s_clock != NULL && s_clock->is_valid != NULL && !s_clock->is_valid()) {
        lv_async_call(gui_ask_for_time_cb, NULL);
    }

    // Last: renders the finished screen once, then turns the backlight on
    gui_idle_init(services != NULL ? &services->display : NULL, services != NULL ? &services->settings : NULL);
}

lv_group_t *gui_get_input_group(void)
{
    return s_input_group;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Create a counter widget: a title, the value, and -, reset and + buttons.
 *        The starting value is loaded from the store and every change is saved back to it.
 * @param parent  Container to create the counter in.
 * @param counter Counter state; must outlive the widget.
 */
static void gui_create_counter(lv_obj_t *parent, gui_counter_t *counter)
{
    int32_t initial_value = 0;
    if (s_store != NULL && s_store->load != NULL && !s_store->load(counter->index, &initial_value)) {
        initial_value = 0;
    }

    counter->subject = lv_subject_create(LV_SUBJECT_TYPE_INT);
    LV_ASSERT_MALLOC(counter->subject);
    lv_subject_set_min_value_int(counter->subject, 0);
    lv_subject_set_int(counter->subject, initial_value);
    lv_subject_add_observer(counter->subject, gui_counter_changed_cb, counter);

    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_set_size(panel, GUI_COUNTER_WIDTH, GUI_COUNTER_HEIGHT);
    lv_obj_set_style_pad_all(panel, GUI_PANEL_PADDING, 0);
    lv_obj_set_scrollable(panel, false);
    lv_obj_align(panel, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *label = lv_label_create(panel);
    lv_label_set_text(label, counter->name);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 0);

    // Value sits directly under the title, leaving the bottom row free for the buttons.
    // TOP_MID alignment is kept by LVGL, so the value stays centered as its width changes.
    int32_t title_height = lv_font_get_line_height(lv_obj_get_style_text_font(label, LV_PART_MAIN));
    lv_obj_t *value = lv_label_create(panel);
    lv_obj_set_style_text_font(value, &lv_font_montserrat_32, 0);
    lv_obj_align(value, LV_ALIGN_TOP_MID, 0, title_height);
    lv_label_bind_text(value, counter->subject, "%d");

    lv_obj_t *btn_dec = gui_create_counter_button(panel, "-", LV_ALIGN_BOTTOM_LEFT, gui_counter_decrement_cb, counter);
    lv_obj_t *btn_reset = gui_create_counter_button(panel, LV_SYMBOL_REFRESH, LV_ALIGN_BOTTOM_MID, gui_counter_reset_clicked_cb, counter);
    lv_obj_t *btn_inc = gui_create_counter_button(panel, "+", LV_ALIGN_BOTTOM_RIGHT, gui_counter_increment_cb, counter);

    lv_group_add_obj(s_input_group, btn_dec);
    lv_group_add_obj(s_input_group, btn_reset);
    lv_group_add_obj(s_input_group, btn_inc);
    if (counter->index == 0) {
        lv_group_focus_obj(btn_inc); // start on Counter 1 "+", not on the clock added before it
    }
}

/**
 * @brief Create a small counter button that calls clicked_cb with the counter as user data.
 */
static lv_obj_t *gui_create_counter_button(lv_obj_t *parent, const char *text, lv_align_t align, lv_event_cb_t clicked_cb, gui_counter_t *counter)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, GUI_COUNTER_BUTTON_SIZE, GUI_COUNTER_BUTTON_SIZE);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_align(btn, align, 0, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(GUI_COLOR_FOCUS), LV_STATE_FOCUSED);

    lv_obj_t *btn_label = lv_label_create(btn);
    lv_label_set_text(btn_label, text);
    lv_obj_center(btn_label);

    lv_obj_add_event_cb(btn, clicked_cb, LV_EVENT_CLICKED, counter);

    return btn;
}

static void gui_counter_increment_cb(lv_event_t *e)
{
    gui_counter_t *counter = lv_event_get_user_data(e);
    lv_subject_set_int(counter->subject, lv_subject_get_int(counter->subject) + 1);
}

static void gui_counter_decrement_cb(lv_event_t *e)
{
    gui_counter_t *counter = lv_event_get_user_data(e);
    lv_subject_set_int(counter->subject, lv_subject_get_int(counter->subject) - 1);
}

/**
 * @brief Ask for confirmation before resetting the counter.
 */
static void gui_counter_reset_clicked_cb(lv_event_t *e)
{
    gui_counter_t *counter = lv_event_get_user_data(e);

    char text[GUI_DIALOG_TEXT_LEN];
    lv_snprintf(text, sizeof(text), "Reset %s?", counter->name);
    gui_confirm_dialog_show(text, gui_counter_reset_confirmed_cb, counter);
}

/**
 * @brief Reset the counter to 0 and persist it immediately.
 */
static void gui_counter_reset_confirmed_cb(void *user_data)
{
    gui_counter_t *counter = user_data;
    lv_subject_set_int(counter->subject, 0);

    if (s_store != NULL && s_store->flush != NULL) {
        s_store->flush();
    }
}

/**
 * @brief Save the counter whenever its value changes (also called once when the observer is added).
 */
static void gui_counter_changed_cb(lv_observer_t *observer, lv_subject_t *subject)
{
    gui_counter_t *counter = lv_observer_get_user_data(observer);

    if (s_store != NULL && s_store->save != NULL) {
        s_store->save(counter->index, lv_subject_get_int(subject));
    }
}

static void gui_ask_for_time_cb(void *user_data)
{
    (void)user_data;
    gui_clock_widget_open_set_time();
}

#ifdef LVGL_LIVE_PREVIEW
// gives the live preview tool a way to initialize your UI
void lvgl_live_preview_init(void)
{
    gui_init(NULL);
}
#endif
