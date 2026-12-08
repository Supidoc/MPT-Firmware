/************************************************************
 * @file    counter_app.c
 * @brief   Counter app: a horizontally scrolling row of counter cards
 * @author  dg
 * @date    02 Oct 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "counter_app.h"
#include "lvgl.h"
#include "gui_theme.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_NO_COUNTERS_TEXT "No counters - add one in " LV_SYMBOL_SETTINGS " Settings"

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief One counter slot. The subject and its save observer live for the whole program; a reload
 *        assigns the slot to another counter. The card exists only while the app is shown.
 */
typedef struct {
    uint8_t id;            /**< Store id of the counter in this slot. */
    bool in_list;          /**< The slot holds a counter of the current list. */
    lv_subject_t *subject; /**< Counter value. */
    lv_obj_t *card;        /**< The card, or NULL. */
} gui_counter_slot_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_counter_create(lv_obj_t *content, lv_group_t *group);
static void gui_counter_destroy(void);
static void gui_counter_build(void);
static void gui_counter_init_card_styles(void);
static gui_counter_slot_t *gui_counter_find_slot(uint8_t id);
static void gui_counter_create_card(lv_obj_t *parent, gui_counter_slot_t *slot, const char *name);
static lv_obj_t *gui_counter_create_button(lv_obj_t *parent, const char *text, lv_align_t align, lv_event_cb_t clicked_cb, gui_counter_slot_t *slot);
static lv_obj_t *gui_counter_create_row(lv_obj_t *parent, size_t count);
static void gui_counter_increment_cb(lv_event_t *e);
static void gui_counter_decrement_cb(lv_event_t *e);
static void gui_counter_focused_cb(lv_event_t *e);
static void gui_counter_key_cb(lv_event_t *e);
static void gui_counter_changed_cb(lv_observer_t *observer, lv_subject_t *subject);

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_app_t s_app = {
    .id = GUI_APP_COUNTER,
    .name = "Counter",
    .icon = LV_SYMBOL_PLUS,
    .in_launcher = true,
    .create = gui_counter_create,
    .destroy = gui_counter_destroy,
    .on_menu = NULL,
};

static const gui_counter_store_t *s_store = NULL;
static lv_obj_t *s_content = NULL; /**< The app's content area while it is shown, else NULL. */
static lv_group_t *s_group = NULL;
static bool s_rebuilding = false;  /**< Suppresses saving and scrolling while slots are reassigned. */
static gui_counter_slot_t s_slots[GUI_COUNTER_MAX];
static gui_counter_info_t s_list[GUI_COUNTER_MAX]; /**< Names, in slot order. */
static size_t s_count = 0;

/* Card styles shared by all cards: local styles would cost LVGL heap (64 kB on the device) per card */
static lv_style_t s_card_style;
static lv_style_t s_title_style;
static lv_style_t s_value_style;
static lv_style_t s_button_style;
static lv_style_t s_button_focused_style;
static bool s_styles_ready = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_counter_init(const gui_counter_store_t *store)
{
    s_store = store;

    // Adding the observer calls it once; no slot is in the list yet, so nothing is saved
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        s_slots[i].subject = lv_subject_create(LV_SUBJECT_TYPE_INT);
        LV_ASSERT_MALLOC(s_slots[i].subject);
        lv_subject_set_min_value_int(s_slots[i].subject, 0);
        lv_subject_add_observer(s_slots[i].subject, gui_counter_changed_cb, &s_slots[i]);
    }

    gui_counter_reload();
}

const gui_app_t *gui_counter_app(void)
{
    return &s_app;
}

const gui_counter_store_t *gui_counter_get_store(void)
{
    return s_store;
}

void gui_counter_reload(void)
{
    gui_counter_info_t list[GUI_COUNTER_MAX];
    int32_t values[GUI_COUNTER_MAX];
    size_t count = s_store != NULL && s_store->list != NULL ? s_store->list(list, GUI_COUNTER_MAX) : 0;

    // Counters that are already in the list keep their current value: the store may not have it
    // yet (saving is debounced). Only new counters are loaded.
    for (size_t i = 0; i < count; i++) {
        if (!gui_counter_get_value(list[i].id, &values[i])) {
            values[i] = 0;
            if (s_store->load != NULL && !s_store->load(list[i].id, &values[i])) {
                values[i] = 0;
            }
        }
    }

    s_rebuilding = true;
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        s_slots[i].in_list = i < count;
        if (i < count) {
            s_slots[i].id = list[i].id;
            s_list[i] = list[i];
            lv_subject_set_int(s_slots[i].subject, values[i]); // not saved: s_rebuilding is set
        }
    }
    s_count = count;
    s_rebuilding = false;

    if (s_content != NULL) {
        gui_counter_build();
    }
}

bool gui_counter_get_value(uint8_t id, int32_t *value)
{
    gui_counter_slot_t *slot = gui_counter_find_slot(id);
    if (value != NULL) {
        *value = slot != NULL ? lv_subject_get_int(slot->subject) : 0;
    }
    return slot != NULL;
}

bool gui_counter_set_value(uint8_t id, int32_t value)
{
    gui_counter_slot_t *slot = gui_counter_find_slot(id);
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

static void gui_counter_create(lv_obj_t *content, lv_group_t *group)
{
    s_content = content;
    s_group = group;
    gui_counter_build();
}

static void gui_counter_destroy(void)
{
    s_content = NULL;
    s_group = NULL;
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        s_slots[i].card = NULL;
    }

    // Leaving the app is a good moment to write debounced values
    if (s_store != NULL && s_store->flush != NULL) {
        s_store->flush();
    }
}

/**
 * @brief (Re)create the cards from the slots and focus the first counter's "+".
 */
static void gui_counter_build(void)
{
    gui_counter_init_card_styles();

    // Deleting the focused button moves the focus through the other buttons being deleted
    s_rebuilding = true;
    lv_group_remove_all_objs(s_group);
    lv_obj_clean(s_content);
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        s_slots[i].card = NULL;
    }

    if (s_count == 0) {
        // The hint takes the focus so that B reaches the app
        lv_obj_t *hint = lv_label_create(s_content);
        lv_label_set_text_static(hint, GUI_NO_COUNTERS_TEXT);
        lv_obj_center(hint);
        lv_obj_add_event_cb(hint, gui_counter_key_cb, LV_EVENT_KEY, NULL);
        lv_group_add_obj(s_group, hint);
        s_rebuilding = false;
        return;
    }

    lv_obj_t *row = gui_counter_create_row(s_content, s_count);
    for (size_t i = 0; i < s_count; i++) {
        gui_counter_create_card(row, &s_slots[i], s_list[i].name);
    }
    s_rebuilding = false;

    // Start on the first counter's "+" (the last child: title, value, "-", "+")
    lv_obj_t *first_inc = lv_obj_get_child(s_slots[0].card, -1);
    lv_group_focus_obj(first_inc);
}

/**
 * @brief Initialize the styles shared by all counter cards.
 */
static void gui_counter_init_card_styles(void)
{
    if (s_styles_ready) {
        return;
    }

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

    s_styles_ready = true;
}

/**
 * @brief Slot holding the counter with this id, or NULL.
 */
static gui_counter_slot_t *gui_counter_find_slot(uint8_t id)
{
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        if (s_slots[i].in_list && s_slots[i].id == id) {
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
static lv_obj_t *gui_counter_create_row(lv_obj_t *parent, size_t count)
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
 */
static void gui_counter_create_card(lv_obj_t *parent, gui_counter_slot_t *slot, const char *name)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_add_style(card, &s_card_style, 0);
    lv_obj_set_scrollable(card, false);
    slot->card = card;

    // A name too wide for the card is cut with dots on a single line
    lv_obj_t *label = lv_label_create(card);
    lv_obj_add_style(label, &s_title_style, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(label, name);

    // The binding is removed automatically when the card is deleted
    lv_obj_t *value_label = lv_label_create(card);
    lv_obj_add_style(value_label, &s_value_style, 0);
    lv_label_bind_text(value_label, slot->subject, "%d");

    lv_obj_t *btn_dec = gui_counter_create_button(card, "-", LV_ALIGN_BOTTOM_LEFT, gui_counter_decrement_cb, slot);
    lv_obj_t *btn_inc = gui_counter_create_button(card, "+", LV_ALIGN_BOTTOM_RIGHT, gui_counter_increment_cb, slot);

    lv_group_add_obj(s_group, btn_dec);
    lv_group_add_obj(s_group, btn_inc);
}

/**
 * @brief Create a small counter button that calls clicked_cb with the slot as user data.
 */
static lv_obj_t *gui_counter_create_button(lv_obj_t *parent, const char *text, lv_align_t align, lv_event_cb_t clicked_cb, gui_counter_slot_t *slot)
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
    lv_obj_add_event_cb(btn, gui_counter_key_cb, LV_EVENT_KEY, NULL);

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
 * @brief Left/Right move between the buttons, B goes home.
 */
static void gui_counter_key_cb(lv_event_t *e)
{
    switch (lv_event_get_key(e)) {
    case LV_KEY_LEFT:
        lv_group_focus_prev(s_group);
        break;
    case LV_KEY_RIGHT:
        lv_group_focus_next(s_group);
        break;
    case LV_KEY_ESC:
        gui_shell_home();
        break;
    default:
        break;
    }
}

/**
 * @brief Save the counter whenever its value changes.
 */
static void gui_counter_changed_cb(lv_observer_t *observer, lv_subject_t *subject)
{
    gui_counter_slot_t *slot = lv_observer_get_user_data(observer);

    if (s_rebuilding || !slot->in_list || s_store == NULL || s_store->save == NULL) {
        return;
    }
    s_store->save(slot->id, lv_subject_get_int(subject));
}
