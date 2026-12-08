/************************************************************
 * @file    gui.c
 * @brief   Main screen: status bar plus a horizontally scrolling row of counter cards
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
#include "fake_counter_store.h"
#include "gui_theme.h"
#include "idle.h"
#include "modal.h"
#include "set_time_dialog.h"
#include "settings.h"
#include "status_bar.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_NO_COUNTERS_TEXT "No counters - add one in " LV_SYMBOL_SETTINGS " Settings"

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief One counter card slot. The subject and its save observer live for the whole program;
 *        a rebuild assigns the slot to another counter and recreates the card.
 */
typedef struct {
    uint8_t id;            /**< Store id of the counter shown in this slot. */
    lv_subject_t *subject; /**< Counter value. */
    lv_obj_t *card;        /**< The card, or NULL if the slot is unused. */
} gui_counter_slot_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_init_card_styles(void);
static gui_counter_slot_t *gui_find_slot(uint8_t id);
static void gui_create_counter(lv_obj_t *parent, gui_counter_slot_t *slot, const gui_counter_info_t *info, int32_t value);
static lv_obj_t *gui_create_counter_button(lv_obj_t *parent, const char *text, lv_align_t align, lv_event_cb_t clicked_cb, gui_counter_slot_t *slot);
static lv_obj_t *gui_create_counter_row(lv_obj_t *parent, size_t count);
static void gui_counter_increment_cb(lv_event_t *e);
static void gui_counter_decrement_cb(lv_event_t *e);
static void gui_counter_focused_cb(lv_event_t *e);
static void gui_counter_changed_cb(lv_observer_t *observer, lv_subject_t *subject);
static void gui_ask_for_time_cb(void *user_data);
static void gui_time_saved_cb(void *user_data);
static void gui_open_settings_cb(void *user_data);
static void gui_sleep_cb(void *user_data);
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
static lv_obj_t *s_content = NULL; /**< Area below the status bar. */
static lv_obj_t *s_row = NULL;     /**< Row of counter cards, or NULL without counters. */
static lv_obj_t *s_hint = NULL;    /**< "No counters" hint, or NULL with counters. */
static bool s_rebuilding = false;  /**< Suppresses saving and scrolling while cards are replaced. */
static gui_counter_slot_t s_slots[GUI_COUNTER_MAX];

/* Card styles shared by all cards: local styles would cost LVGL heap (64 kB on the device) per card */
static lv_style_t s_card_style;
static lv_style_t s_title_style;
static lv_style_t s_value_style;
static lv_style_t s_button_style;
static lv_style_t s_button_focused_style;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_init(const gui_services_t *services)
{
    s_store = services != NULL ? &services->counter_store : gui_fake_counter_store();
    s_clock = services != NULL ? &services->clock : NULL;

    gui_battery_subjects_init();

    s_input_group = lv_group_create();
    lv_group_set_wrap(s_input_group, true);

    // The settings button is added to the group first, so Prev from the first counter's "-" reaches it
    s_content = gui_status_bar_create(lv_screen_active(), s_clock, s_input_group);
    if (s_content == NULL) {
        return;
    }

    lv_obj_set_style_bg_color(s_content, lv_color_hex(GUI_COLOR_CONTENT_BG), 0);
    lv_obj_set_style_bg_opa(s_content, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_content, 0, 0);
    lv_obj_set_scrollable(s_content, false);

    gui_init_card_styles();

    // Adding the observer calls it once; no slot has a card yet, so nothing is saved
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        s_slots[i].subject = lv_subject_create(LV_SUBJECT_TYPE_INT);
        LV_ASSERT_MALLOC(s_slots[i].subject);
        lv_subject_set_min_value_int(s_slots[i].subject, 0);
        lv_subject_add_observer(s_slots[i].subject, gui_counter_changed_cb, &s_slots[i]);
    }

    gui_rebuild_counters();

    gui_status_bar_set_settings_cb(gui_open_settings_cb, NULL);
    gui_idle_add_sleep_hook(gui_sleep_cb, NULL);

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

const gui_counter_store_t *gui_get_counter_store(void)
{
    return s_store;
}

void gui_rebuild_counters(void)
{
    if (s_content == NULL) {
        return;
    }

    gui_counter_info_t list[GUI_COUNTER_MAX];
    int32_t values[GUI_COUNTER_MAX];
    size_t count = s_store->list != NULL ? s_store->list(list, GUI_COUNTER_MAX) : 0;

    // Counters that already have a card keep their current value: the store may not have it yet
    // (saving is debounced). Only new counters are loaded.
    for (size_t i = 0; i < count; i++) {
        if (!gui_get_counter_value(list[i].id, &values[i])) {
            values[i] = 0;
            if (s_store->load != NULL && !s_store->load(list[i].id, &values[i])) {
                values[i] = 0;
            }
        }
    }

    // Deleting the focused button moves the focus through the other buttons being deleted
    s_rebuilding = true;
    if (s_row != NULL) {
        lv_obj_delete(s_row);
        s_row = NULL;
    }
    if (s_hint != NULL) {
        lv_obj_delete(s_hint);
        s_hint = NULL;
    }
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        s_slots[i].card = NULL;
    }

    if (count == 0) {
        // Only the settings button is left in the group, so it has the focus
        s_hint = lv_label_create(s_content);
        lv_label_set_text_static(s_hint, GUI_NO_COUNTERS_TEXT);
        lv_obj_center(s_hint);
        s_rebuilding = false;
        return;
    }

    s_row = gui_create_counter_row(s_content, count);
    for (size_t i = 0; i < count; i++) {
        gui_create_counter(s_row, &s_slots[i], &list[i], values[i]);
    }
    s_rebuilding = false;

    // Start on the first counter's "+" (the last child: title, value, "-", "+")
    lv_obj_t *first_inc = lv_obj_get_child(s_slots[0].card, -1);
    lv_group_focus_obj(first_inc);
}

bool gui_get_counter_value(uint8_t id, int32_t *value)
{
    gui_counter_slot_t *slot = gui_find_slot(id);
    if (slot == NULL) {
        if (value != NULL) {
            *value = 0;
        }
        return false;
    }

    if (value != NULL) {
        *value = lv_subject_get_int(slot->subject);
    }
    return true;
}

bool gui_set_counter_value(uint8_t id, int32_t value)
{
    gui_counter_slot_t *slot = gui_find_slot(id);
    if (slot == NULL) {
        return false;
    }

    // The observer saves it to the store
    lv_subject_set_int(slot->subject, value);
    return true;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Initialize the styles shared by all counter cards.
 */
static void gui_init_card_styles(void)
{
    // Title on top (cut with dots if too wide), value directly under it, leaving the bottom row
    // free for the buttons. TOP_MID alignment is kept by LVGL, so the value stays centered as its
    // width changes.
    int32_t title_height = lv_font_get_line_height(LV_FONT_DEFAULT);

    lv_style_init(&s_card_style);
    lv_style_set_size(&s_card_style, GUI_COUNTER_WIDTH, GUI_COUNTER_HEIGHT);
    lv_style_set_pad_all(&s_card_style, GUI_PANEL_PADDING);

    lv_style_init(&s_title_style);
    lv_style_set_size(&s_title_style, lv_pct(100), title_height);
    lv_style_set_text_align(&s_title_style, LV_TEXT_ALIGN_CENTER);
    lv_style_set_align(&s_title_style, LV_ALIGN_TOP_MID);

    lv_style_init(&s_value_style);
    lv_style_set_text_font(&s_value_style, &lv_font_montserrat_32);
    lv_style_set_align(&s_value_style, LV_ALIGN_TOP_MID);
    lv_style_set_y(&s_value_style, title_height);

    lv_style_init(&s_button_style);
    lv_style_set_size(&s_button_style, GUI_COUNTER_BUTTON_SIZE, GUI_COUNTER_BUTTON_SIZE);
    lv_style_set_pad_all(&s_button_style, 0);

    lv_style_init(&s_button_focused_style);
    lv_style_set_border_color(&s_button_focused_style, lv_color_hex(GUI_COLOR_FOCUS));
}

/**
 * @brief Slot whose card shows the counter with this id, or NULL.
 */
static gui_counter_slot_t *gui_find_slot(uint8_t id)
{
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        if (s_slots[i].card != NULL && s_slots[i].id == id) {
            return &s_slots[i];
        }
    }
    return NULL;
}

/**
 * @brief Create the row holding the cards. Padding and gap are chosen so that
 *        GUI_COUNTERS_VISIBLE cards fill it exactly; more cards scroll horizontally.
 * @param parent Container to create the row in.
 * @param count  Number of cards that will be added.
 */
static lv_obj_t *gui_create_counter_row(lv_obj_t *parent, size_t count)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_size(row, GUI_COUNTER_PANEL_WIDTH, GUI_COUNTER_PANEL_HEIGHT);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);

    int32_t border = lv_obj_get_style_border_width(row, LV_PART_MAIN);
    int32_t gap = (GUI_COUNTER_PANEL_WIDTH - 2 * border - GUI_COUNTERS_VISIBLE * GUI_COUNTER_WIDTH)
                  / (GUI_COUNTERS_VISIBLE + 1);
    lv_obj_set_style_pad_hor(row, gap, 0);
    lv_obj_set_style_pad_column(row, gap, 0);
    lv_obj_set_style_pad_ver(row, GUI_COUNTER_PANEL_PAD_VER, 0);

    // Fewer cards than fit are centered; START keeps overflowing cards to the right, ready to scroll
    lv_flex_align_t main_align = count < GUI_COUNTERS_VISIBLE ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START;
    lv_obj_set_flex_align(row, main_align, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_set_scrollable(row, count > GUI_COUNTERS_VISIBLE);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    // Even a hidden scrollbar fades with a transition on the SCROLLED state, redrawing the whole
    // row twice more after each scroll; without its styles a scroll is a single redraw
    lv_obj_remove_style(row, NULL, LV_PART_SCROLLBAR | LV_STATE_ANY);

    return row;
}

/**
 * @brief Create a counter card: the name, the value, and - and + buttons.
 *        Every change of the value is saved to the store.
 * @param parent Row to create the card in.
 * @param slot   Slot to show the counter in.
 * @param info   Counter to show.
 * @param value  Value to start with.
 */
static void gui_create_counter(lv_obj_t *parent, gui_counter_slot_t *slot, const gui_counter_info_t *info, int32_t value)
{
    slot->id = info->id;
    lv_subject_set_int(slot->subject, value); // not saved back: s_rebuilding is set

    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_add_style(card, &s_card_style, 0);
    lv_obj_set_scrollable(card, false);
    slot->card = card;

    // A name too wide for the card is cut with dots on a single line
    lv_obj_t *label = lv_label_create(card);
    lv_obj_add_style(label, &s_title_style, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(label, info->name);

    // The binding is removed automatically when the card is deleted
    lv_obj_t *value_label = lv_label_create(card);
    lv_obj_add_style(value_label, &s_value_style, 0);
    lv_label_bind_text(value_label, slot->subject, "%d");

    lv_obj_t *btn_dec = gui_create_counter_button(card, "-", LV_ALIGN_BOTTOM_LEFT, gui_counter_decrement_cb, slot);
    lv_obj_t *btn_inc = gui_create_counter_button(card, "+", LV_ALIGN_BOTTOM_RIGHT, gui_counter_increment_cb, slot);

    lv_group_add_obj(s_input_group, btn_dec);
    lv_group_add_obj(s_input_group, btn_inc);
}

/**
 * @brief Create a small counter button that calls clicked_cb with the slot as user data.
 */
static lv_obj_t *gui_create_counter_button(lv_obj_t *parent, const char *text, lv_align_t align, lv_event_cb_t clicked_cb, gui_counter_slot_t *slot)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_add_style(btn, &s_button_style, 0);
    lv_obj_add_style(btn, &s_button_focused_style, LV_STATE_FOCUSED);
    lv_obj_set_style_align(btn, align, 0);

    // LVGL's own scroll-on-focus animates, which redraws the whole row every frame on the slow
    // SPI display; gui_counter_focused_cb() jumps instead
    lv_obj_set_scroll_on_focus(btn, false);

    lv_obj_t *btn_label = lv_label_create(btn);
    lv_label_set_text_static(btn_label, text);
    lv_obj_center(btn_label);

    lv_obj_add_event_cb(btn, clicked_cb, LV_EVENT_CLICKED, slot);
    lv_obj_add_event_cb(btn, gui_counter_focused_cb, LV_EVENT_FOCUSED, NULL);

    return btn;
}

static void gui_counter_increment_cb(lv_event_t *e)
{
    gui_counter_slot_t *slot = lv_event_get_user_data(e);
    lv_subject_set_int(slot->subject, lv_subject_get_int(slot->subject) + 1);
}

static void gui_counter_decrement_cb(lv_event_t *e)
{
    gui_counter_slot_t *slot = lv_event_get_user_data(e);
    lv_subject_set_int(slot->subject, lv_subject_get_int(slot->subject) - 1);
}

/**
 * @brief Scroll the row without animation so the focused button's card is fully visible.
 */
static void gui_counter_focused_cb(lv_event_t *e)
{
    if (s_rebuilding) {
        return;
    }

    lv_obj_t *card = lv_obj_get_parent(lv_event_get_target_obj(e));
    lv_obj_scroll_to_view(card, LV_ANIM_OFF);
}

/**
 * @brief Save the counter whenever its value changes.
 */
static void gui_counter_changed_cb(lv_observer_t *observer, lv_subject_t *subject)
{
    gui_counter_slot_t *slot = lv_observer_get_user_data(observer);

    if (s_rebuilding || slot->card == NULL || s_store->save == NULL) {
        return;
    }
    s_store->save(slot->id, lv_subject_get_int(subject));
}

static void gui_ask_for_time_cb(void *user_data)
{
    (void)user_data;
    // Stays open when the screen turns off: the device needs the time
    gui_set_time_dialog_show(s_clock, gui_time_saved_cb, NULL, true);
}

static void gui_time_saved_cb(void *user_data)
{
    (void)user_data;
    gui_clock_widget_refresh();
}

static void gui_open_settings_cb(void *user_data)
{
    (void)user_data;
    gui_settings_open(s_clock);
}

/**
 * @brief Screen turned off: close dialogs without saving and return to the main screen.
 *        A dialog that must stay open (the clock is not set) keeps everything as it is.
 */
static void gui_sleep_cb(void *user_data)
{
    (void)user_data;

    if (!gui_modal_cancel_open()) {
        return;
    }
    gui_settings_close();
}

#ifdef LVGL_LIVE_PREVIEW
// gives the live preview tool a way to initialize your UI
void lvgl_live_preview_init(void)
{
    gui_init(NULL);
}
#endif
