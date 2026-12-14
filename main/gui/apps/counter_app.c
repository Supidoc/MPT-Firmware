/************************************************************
 * @file    counter_app.c
 * @brief   Counter app: a carousel of counter cards
 * @author  dg
 * @date    02 Oct 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "counter_app.h"
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "action_dialog.h"
#include "confirm_dialog.h"
#include "counter_history_view.h"
#include "gui_theme.h"
#include "text_input_dialog.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_NO_COUNTERS_TEXT "No counters yet - press Start to add one"
#define GUI_NEW_COUNTER_NAME "Counter %u"
#define GUI_COUNTER_TEXT_MAX 48 /* dialog questions */
#define GUI_COUNTER_VALUE_Y 8   /* value below the card's center, under the name */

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

/** Entries of the options menu. */
typedef enum {
    GUI_COUNTER_ACTION_HISTORY,
    GUI_COUNTER_ACTION_RENAME,
    GUI_COUNTER_ACTION_RESET,
    GUI_COUNTER_ACTION_CLEAR_HISTORY,
    GUI_COUNTER_ACTION_DELETE,
    GUI_COUNTER_ACTION_ADD,
    GUI_COUNTER_ACTION_COUNT,
} gui_counter_action_t;

/** Dialog to open once the options menu is gone. */
typedef enum {
    GUI_COUNTER_DIALOG_NONE,
    GUI_COUNTER_DIALOG_HISTORY, /* not a dialog: the history view replaces the cards */
    GUI_COUNTER_DIALOG_RENAME,
    GUI_COUNTER_DIALOG_RESET,
    GUI_COUNTER_DIALOG_CLEAR_HISTORY,
    GUI_COUNTER_DIALOG_DELETE,
} gui_counter_dialog_t;

/** Edges of the focus frame. */
typedef enum {
    GUI_FRAME_TOP,
    GUI_FRAME_BOTTOM,
    GUI_FRAME_LEFT,
    GUI_FRAME_RIGHT,
    GUI_FRAME_COUNT,
} gui_frame_edge_t;

/** Screen sides of the carousel. */
typedef enum {
    GUI_SIDE_LEFT,
    GUI_SIDE_RIGHT,
    GUI_SIDE_COUNT,
} gui_side_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_counter_create(lv_obj_t *content, lv_group_t *group);
static void gui_counter_destroy(void);
static void gui_counter_menu(void);
static void gui_counter_build(void);
static void gui_counter_clear_content(void);
static void gui_counter_init_styles(void);
static gui_counter_slot_t *gui_counter_find_slot(uint8_t id);
static lv_obj_t *gui_counter_create_row(lv_obj_t *parent);
static void gui_counter_create_stacks(lv_obj_t *parent);
static void gui_counter_layout(void);
static void gui_counter_place_cards(int32_t extra);
static void gui_counter_slide_exec_cb(void *var, int32_t value);
static void gui_counter_slide_completed_cb(lv_anim_t *anim);
static void gui_counter_create_card(lv_obj_t *parent, gui_counter_slot_t *slot, const char *name);
static void gui_counter_create_frame(void);
static void gui_counter_select(size_t index);
static void gui_counter_step(int32_t delta);
static void gui_counter_key_cb(lv_event_t *e);
static void gui_counter_changed_cb(lv_observer_t *observer, lv_subject_t *subject);
static void gui_counter_action_cb(size_t index, void *user_data);
static void gui_counter_add(void);
static void gui_counter_open_dialog(gui_counter_dialog_t dialog);
static void gui_counter_dialog_async_cb(void *user_data);
static void gui_counter_renamed_cb(const char *text, void *user_data);
static void gui_counter_reset_confirmed_cb(void *user_data);
static void gui_counter_record(uint8_t id, int32_t change);
static void gui_counter_delete_confirmed_cb(void *user_data);
static void gui_counter_clear_history_confirmed_cb(void *user_data);
static void gui_counter_history_back_cb(size_t index);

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
    .on_menu = gui_counter_menu,
};

static const char *const s_action_names[GUI_COUNTER_ACTION_COUNT] = {
    [GUI_COUNTER_ACTION_HISTORY]       = "History",
    [GUI_COUNTER_ACTION_RENAME]        = "Rename",
    [GUI_COUNTER_ACTION_RESET]         = "Reset",
    [GUI_COUNTER_ACTION_CLEAR_HISTORY] = "Clear history",
    [GUI_COUNTER_ACTION_DELETE]        = "Delete",
    [GUI_COUNTER_ACTION_ADD]           = "Add counter",
};

static const gui_counter_store_t *s_store = NULL;
static const gui_history_service_t *s_history = NULL;
static lv_obj_t *s_content = NULL; /**< The app's content area while it is shown, else NULL. */
static lv_group_t *s_group = NULL;
static lv_obj_t *s_frame[GUI_FRAME_COUNT]; /**< Focus frame around the selected card. */
static lv_obj_t *s_row = NULL;      /**< Clipping container holding the cards. */
static lv_obj_t *s_stack[GUI_SIDE_COUNT][GUI_COUNTER_STACK_MAX]; /**< Strips for further hidden cards. */
static size_t s_first = 0;          /**< First fully visible card. */
static int32_t s_offset = 0;        /**< Horizontal offset of all cards while sliding, else 0. */
static bool s_rebuilding = false;  /**< Suppresses saving while slots are reassigned. */
static gui_counter_slot_t s_slots[GUI_COUNTER_MAX];
static gui_counter_info_t s_list[GUI_COUNTER_MAX]; /**< Names, in slot order. */
static size_t s_count = 0;
static size_t s_selected = 0; /**< Selected card; kept while the app is closed. */

/* Options menu: the actions offered and the dialog to open next */
static gui_counter_action_t s_menu_actions[GUI_COUNTER_ACTION_COUNT];
static const char *s_menu_names[GUI_COUNTER_ACTION_COUNT];
static gui_counter_dialog_t s_pending_dialog = GUI_COUNTER_DIALOG_NONE;

/* Styles shared by all cards: local styles would cost LVGL heap (64 kB on the device) per card */
static lv_style_t s_card_style;
static lv_style_t s_title_style;
static lv_style_t s_value_style;
static lv_style_t s_frame_style;
static bool s_styles_ready = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_counter_init(const gui_counter_store_t *store, const gui_history_service_t *history)
{
    s_store = store;
    s_history = history;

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

size_t gui_counter_get_selected(void)
{
    return s_selected;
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
    gui_counter_history_close();
    lv_async_call_cancel(gui_counter_dialog_async_cb, NULL);
    s_pending_dialog = GUI_COUNTER_DIALOG_NONE;
    s_content = NULL;
    s_group = NULL;
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        s_slots[i].card = NULL;
    }
    for (size_t i = 0; i < GUI_FRAME_COUNT; i++) {
        s_frame[i] = NULL;
    }
    lv_anim_delete(&s_offset, gui_counter_slide_exec_cb);
    s_offset = 0;
    s_row = NULL;
    lv_memzero(s_stack, sizeof(s_stack));

    // Leaving the app is a good moment to write debounced values and the history
    if (s_store != NULL && s_store->flush != NULL) {
        s_store->flush();
    }
    if (s_history != NULL && s_history->flush != NULL) {
        s_history->flush();
    }
}

/**
 * @brief Start: History / Rename / Reset / Clear history / Delete the selected counter, or add one.
 *        In the history view: its own options.
 */
static void gui_counter_menu(void)
{
    if (gui_counter_history_is_open()) {
        gui_counter_history_menu();
        return;
    }

    bool has_history = s_history != NULL && s_history->get != NULL;
    size_t count = 0;
    if (s_count > 0) {
        if (has_history) {
            s_menu_actions[count++] = GUI_COUNTER_ACTION_HISTORY;
        }
        s_menu_actions[count++] = GUI_COUNTER_ACTION_RENAME;
        s_menu_actions[count++] = GUI_COUNTER_ACTION_RESET;
        if (has_history && s_history->clear != NULL) {
            s_menu_actions[count++] = GUI_COUNTER_ACTION_CLEAR_HISTORY;
        }
        s_menu_actions[count++] = GUI_COUNTER_ACTION_DELETE;
    }
    if (s_count < GUI_COUNTER_MAX && s_store != NULL && s_store->add != NULL) {
        s_menu_actions[count++] = GUI_COUNTER_ACTION_ADD;
    }
    if (count == 0) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        s_menu_names[i] = s_action_names[s_menu_actions[i]];
    }

    const char *title = s_count > 0 ? s_list[s_selected].name : "Counters";
    gui_action_dialog_show(title, s_menu_names, count, gui_counter_action_cb, NULL);
}

/**
 * @brief (Re)create the cards from the slots and select the remembered card.
 *        A single page object has the focus and receives the keys; the cards are not focusable.
 */
static void gui_counter_build(void)
{
    gui_counter_init_styles();
    gui_counter_clear_content();

    lv_obj_t *page = lv_obj_create(s_content);
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(page, false);
    lv_obj_set_scroll_on_focus(page, false);
    lv_obj_add_event_cb(page, gui_counter_key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(s_group, page);

    if (s_count == 0) {
        lv_obj_t *hint = lv_label_create(page);
        lv_label_set_text_static(hint, GUI_NO_COUNTERS_TEXT);
        lv_obj_set_style_text_color(hint, lv_color_hex(GUI_COLOR_SECONDARY_TEXT), 0);
        lv_obj_center(hint);
        s_selected = 0;
        return;
    }

    s_row = gui_counter_create_row(page);
    for (size_t i = 0; i < s_count; i++) {
        gui_counter_create_card(s_row, &s_slots[i], s_list[i].name);
    }
    gui_counter_create_stacks(page);
    gui_counter_create_frame();

    s_first = 0;
    gui_counter_select(LV_MIN(s_selected, s_count - 1));
    gui_counter_layout();
}

/**
 * @brief Delete everything in the content area (the cards or the history view) and forget it.
 */
static void gui_counter_clear_content(void)
{
    if (gui_counter_history_is_open()) {
        gui_counter_history_close();
        gui_shell_set_title(s_app.name);
    }

    lv_group_remove_all_objs(s_group);
    lv_obj_clean(s_content);
    for (size_t i = 0; i < GUI_COUNTER_MAX; i++) {
        s_slots[i].card = NULL;
    }
    for (size_t i = 0; i < GUI_FRAME_COUNT; i++) {
        s_frame[i] = NULL;
    }
    lv_anim_delete(&s_offset, gui_counter_slide_exec_cb);
    s_offset = 0;
    s_row = NULL;
    lv_memzero(s_stack, sizeof(s_stack));
}

/**
 * @brief Initialize the styles shared by all counter cards.
 */
static void gui_counter_init_styles(void)
{
    if (s_styles_ready) {
        return;
    }

    // Without theme styles: no padding (children are placed by alignment), no border (the focus
    // frame is drawn by separate edge objects, see gui_counter_create_frame())
    lv_style_init(&s_card_style);
    lv_style_set_size(&s_card_style, GUI_COUNTER_WIDTH, GUI_COUNTER_HEIGHT);
    lv_style_set_radius(&s_card_style, GUI_COUNTER_RADIUS);
    lv_style_set_bg_color(&s_card_style, lv_color_hex(GUI_COLOR_CARD_BG));
    lv_style_set_bg_opa(&s_card_style, LV_OPA_COVER);
    lv_style_set_text_color(&s_card_style, lv_color_white());

    // Name on top (cut with dots if too wide), the value centered below it. Alignment is kept by
    // LVGL, so the value stays centered as its width changes.
    lv_style_init(&s_title_style);
    lv_style_set_size(&s_title_style, GUI_COUNTER_WIDTH - 2 * GUI_PANEL_PADDING, lv_font_get_line_height(LV_FONT_DEFAULT));
    lv_style_set_text_align(&s_title_style, LV_TEXT_ALIGN_CENTER);
    lv_style_set_align(&s_title_style, LV_ALIGN_TOP_MID);
    lv_style_set_y(&s_title_style, GUI_PANEL_PADDING);

    lv_style_init(&s_value_style);
    lv_style_set_text_font(&s_value_style, &lv_font_montserrat_32);
    lv_style_set_align(&s_value_style, LV_ALIGN_CENTER);
    lv_style_set_y(&s_value_style, GUI_COUNTER_VALUE_Y);

    lv_style_init(&s_frame_style);
    lv_style_set_bg_color(&s_frame_style, lv_color_hex(GUI_COLOR_FOCUS));
    lv_style_set_bg_opa(&s_frame_style, LV_OPA_COVER);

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
 * @brief Create the clipping container of the carousel. Cards are placed in it absolutely by
 *        gui_counter_layout(); the outermost cards are cut at its edges, so only a strip of them
 *        "peeks" into the screen as a hint that there are more.
 */
static lv_obj_t *gui_counter_create_row(lv_obj_t *parent)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, GUI_COUNTER_ROW_WIDTH, GUI_COUNTER_HEIGHT);
    lv_obj_center(row);
    lv_obj_set_scrollable(row, false);
    return row;
}

/**
 * @brief Create the stack strips outside both edges of the row: thinner, darker card edges
 *        standing for further hidden cards behind the peeking one.
 */
static void gui_counter_create_stacks(lv_obj_t *parent)
{
    for (size_t side = 0; side < GUI_SIDE_COUNT; side++) {
        for (size_t depth = 0; depth < GUI_COUNTER_STACK_MAX; depth++) {
            lv_obj_t *strip = lv_obj_create(parent);
            lv_obj_remove_style_all(strip);
            lv_obj_add_style(strip, &s_card_style, 0);
            int32_t shrink = (int32_t)(depth + 1) * GUI_COUNTER_STACK_SHRINK;
            lv_obj_set_size(strip, GUI_COUNTER_STACK_STEP, GUI_COUNTER_HEIGHT - 2 * shrink);
            lv_obj_set_style_bg_color(strip, lv_color_darken(lv_color_hex(GUI_COLOR_CARD_BG),
                                                             (lv_opa_t)((depth + 1) * GUI_COUNTER_STACK_DARKEN)), 0);
            lv_obj_set_scrollable(strip, false);

            // Each deeper strip sits one step further out from the row edge. Placed relative to
            // the page center: the row is centered in it, but not laid out yet
            int32_t x = GUI_COUNTER_ROW_WIDTH / 2 + (int32_t)depth * GUI_COUNTER_STACK_STEP + GUI_COUNTER_STACK_STEP / 2;
            lv_obj_align(strip, LV_ALIGN_CENTER, side == GUI_SIDE_LEFT ? -x : x, 0);
            lv_obj_set_hidden(strip, true);
            s_stack[side][depth] = strip;
        }
    }
}

/**
 * @brief Place the cards for the current window (s_first): GUI_COUNTERS_VISIBLE full cards, the
 *        neighbours peeking in at the edges and stack strips for any further hidden cards.
 *        With few cards they are simply centered. Only called when the window changes, since it
 *        redraws the whole row.
 */
static void gui_counter_layout(void)
{
    if (s_row == NULL) {
        return;
    }

    gui_counter_place_cards(0);

    size_t hidden_left = s_first;
    size_t hidden_right = s_count > s_first + GUI_COUNTERS_VISIBLE ? s_count - s_first - GUI_COUNTERS_VISIBLE : 0;
    for (size_t depth = 0; depth < GUI_COUNTER_STACK_MAX; depth++) {
        // The first hidden card per side is the peeking one; strips stand for the ones behind it
        lv_obj_set_hidden(s_stack[GUI_SIDE_LEFT][depth], hidden_left < depth + 2);
        lv_obj_set_hidden(s_stack[GUI_SIDE_RIGHT][depth], hidden_right < depth + 2);
    }
}

/**
 * @brief Create a counter card: the name and the value.
 */
static void gui_counter_create_card(lv_obj_t *parent, gui_counter_slot_t *slot, const char *name)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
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
}

/**
 * @brief Create the focus frame: four thin edge objects that are moved into the selected card.
 *        A border style on the card itself would redraw the whole card on every selection; moving
 *        the edges redraws only the strips they leave and enter.
 */
static void gui_counter_create_frame(void)
{
    for (size_t i = 0; i < GUI_FRAME_COUNT; i++) {
        lv_obj_t *edge = lv_obj_create(s_slots[0].card);
        lv_obj_remove_style_all(edge);
        lv_obj_add_style(edge, &s_frame_style, 0);
        lv_obj_set_clickable(edge, false);
        s_frame[i] = edge;
    }

    lv_obj_set_size(s_frame[GUI_FRAME_TOP], LV_PCT(100), GUI_FOCUS_BORDER_WIDTH);
    lv_obj_set_size(s_frame[GUI_FRAME_BOTTOM], LV_PCT(100), GUI_FOCUS_BORDER_WIDTH);
    lv_obj_set_size(s_frame[GUI_FRAME_LEFT], GUI_FOCUS_BORDER_WIDTH, LV_PCT(100));
    lv_obj_set_size(s_frame[GUI_FRAME_RIGHT], GUI_FOCUS_BORDER_WIDTH, LV_PCT(100));
    lv_obj_align(s_frame[GUI_FRAME_TOP], LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_align(s_frame[GUI_FRAME_BOTTOM], LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_align(s_frame[GUI_FRAME_LEFT], LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(s_frame[GUI_FRAME_RIGHT], LV_ALIGN_RIGHT_MID, 0, 0);
}

/**
 * @brief Position the cards for the window s_first, shifted by s_offset.
 * @param extra Additional cards to show beyond each peeking neighbour (cards sliding in or out).
 */
static void gui_counter_place_cards(int32_t extra)
{
    const int32_t pitch = GUI_COUNTER_WIDTH + GUI_COUNTER_GAP;
    int32_t x0;
    if (s_count <= GUI_COUNTERS_VISIBLE) {
        int32_t total = (int32_t)s_count * pitch - GUI_COUNTER_GAP;
        x0 = (GUI_COUNTER_ROW_WIDTH - total) / 2;
        s_first = 0;
    } else {
        x0 = GUI_COUNTER_PEEK + GUI_COUNTER_GAP;
    }

    for (size_t i = 0; i < s_count; i++) {
        lv_obj_t *card = s_slots[i].card;
        int32_t pos = (int32_t)i - (int32_t)s_first;
        // Cards beyond the peeking neighbours are hidden instead of drawn outside the row
        bool shown = pos >= -1 - extra && pos <= GUI_COUNTERS_VISIBLE + extra;
        lv_obj_set_hidden(card, !shown);
        if (shown) {
            lv_obj_set_pos(card, x0 + pos * pitch + s_offset, 0);
        }
    }
}

static void gui_counter_slide_exec_cb(void *var, int32_t value)
{
    (void)var;
    s_offset = value;
    // Show the cards that are sliding in or out on both sides
    int32_t pitch = GUI_COUNTER_WIDTH + GUI_COUNTER_GAP;
    gui_counter_place_cards(LV_ABS(value) / pitch + 1);
}

static void gui_counter_slide_completed_cb(lv_anim_t *anim)
{
    (void)anim;
    s_offset = 0;
    gui_counter_layout();
}

/**
 * @brief Select a card: move the focus frame into it and, if it is outside the window of fully
 *        visible cards, shift the window (no animation: every frame would redraw the whole row on
 *        the slow SPI display).
 */
static void gui_counter_select(size_t index)
{
    if (index >= s_count || s_slots[index].card == NULL) {
        return;
    }
    s_selected = index;

    lv_obj_t *card = s_slots[index].card;
    for (size_t i = 0; i < GUI_FRAME_COUNT; i++) {
        if (s_frame[i] != NULL && lv_obj_get_parent(s_frame[i]) != card) {
            // Invalidate while still in the old card: lv_obj_set_parent() invalidates only after
            // reparenting, clipped to the new card, which would leave the old frame on screen
            lv_obj_invalidate(s_frame[i]);
            lv_obj_set_parent(s_frame[i], card);
        }
    }

    size_t first = s_first;
    if (index < first) {
        first = index;
    } else if (index >= first + GUI_COUNTERS_VISIBLE) {
        first = index + 1 - GUI_COUNTERS_VISIBLE;
    }
    if (first != s_first) {
        // Slide the cards from where they are now (also mid-slide) to their new place. Short, so
        // that the few frames the SPI display manages per slide still look smooth.
        int32_t pitch = GUI_COUNTER_WIDTH + GUI_COUNTER_GAP;
        int32_t start = s_offset + ((int32_t)first - (int32_t)s_first) * pitch;
        lv_anim_delete(&s_offset, gui_counter_slide_exec_cb);
        s_first = first;
        gui_counter_layout();

        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, &s_offset);
        lv_anim_set_exec_cb(&anim, gui_counter_slide_exec_cb);
        lv_anim_set_values(&anim, start, 0);
        lv_anim_set_duration(&anim, GUI_COUNTER_SLIDE_MS);
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
        lv_anim_set_completed_cb(&anim, gui_counter_slide_completed_cb);
        gui_counter_slide_exec_cb(&s_offset, start);
        lv_anim_start(&anim);
    }
}

/**
 * @brief Change the selected counter by delta.
 */
static void gui_counter_step(int32_t delta)
{
    if (s_selected >= s_count) {
        return;
    }
    lv_subject_t *subject = s_slots[s_selected].subject;
    int32_t before = lv_subject_get_int(subject);
    lv_subject_set_int(subject, before + delta);

    // The value stops at 0
    gui_counter_record(s_slots[s_selected].id, lv_subject_get_int(subject) - before);
}

/**
 * @brief Add a change of a counter's value to its history, which the history view walks back from
 *        the current value: every change of the value by the user goes in, a reset too.
 */
static void gui_counter_record(uint8_t id, int32_t change)
{
    if (change != 0 && s_history != NULL && s_history->record != NULL) {
        s_history->record(id, change);
    }
}

/**
 * @brief Left/Right select the card, Up and A count up, Down counts down (holding Up/Down
 *        repeats: LVGL sends the key again), B goes home. A acts on press here: it never opens
 *        anything, so the release has nothing to reach.
 */
static void gui_counter_key_cb(lv_event_t *e)
{
    switch (lv_event_get_key(e)) {
    case LV_KEY_LEFT:
        if (s_selected > 0) {
            gui_counter_select(s_selected - 1);
        }
        break;
    case LV_KEY_RIGHT:
        gui_counter_select(s_selected + 1);
        break;
    case LV_KEY_UP:
    case LV_KEY_ENTER:
        gui_counter_step(1);
        break;
    case LV_KEY_DOWN:
        gui_counter_step(-1);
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

/**
 * @brief An entry of the options menu was chosen. The menu is closed but its box is deleted
 *        asynchronously, so a follow-up dialog is opened asynchronously too.
 */
static void gui_counter_action_cb(size_t index, void *user_data)
{
    (void)user_data;

    switch (s_menu_actions[index]) {
    case GUI_COUNTER_ACTION_HISTORY:
        gui_counter_open_dialog(GUI_COUNTER_DIALOG_HISTORY);
        break;
    case GUI_COUNTER_ACTION_CLEAR_HISTORY:
        gui_counter_open_dialog(GUI_COUNTER_DIALOG_CLEAR_HISTORY);
        break;
    case GUI_COUNTER_ACTION_RENAME:
        gui_counter_open_dialog(GUI_COUNTER_DIALOG_RENAME);
        break;
    case GUI_COUNTER_ACTION_RESET:
        gui_counter_open_dialog(GUI_COUNTER_DIALOG_RESET);
        break;
    case GUI_COUNTER_ACTION_DELETE:
        gui_counter_open_dialog(GUI_COUNTER_DIALOG_DELETE);
        break;
    case GUI_COUNTER_ACTION_ADD:
        gui_counter_add();
        break;
    default:
        break;
    }
}

/**
 * @brief Append "Counter N" with the lowest unused N, select it and offer to rename it.
 */
static void gui_counter_add(void)
{
    char name[GUI_COUNTER_NAME_MAX + 1];

    // With at most GUI_COUNTER_MAX - 1 counters, one of 1..GUI_COUNTER_MAX is free
    for (unsigned n = 1; n <= GUI_COUNTER_MAX; n++) {
        snprintf(name, sizeof(name), GUI_NEW_COUNTER_NAME, n);
        bool used = false;
        for (size_t i = 0; i < s_count && !used; i++) {
            used = strcmp(s_list[i].name, name) == 0;
        }
        if (!used) {
            break;
        }
    }

    uint8_t id = 0;
    if (s_store == NULL || s_store->add == NULL || !s_store->add(name, &id)) {
        return;
    }

    // The new counter is the last one of the list
    s_selected = s_count;
    gui_counter_reload();
    gui_counter_open_dialog(GUI_COUNTER_DIALOG_RENAME);
}

static void gui_counter_open_dialog(gui_counter_dialog_t dialog)
{
    s_pending_dialog = dialog;
    lv_async_call(gui_counter_dialog_async_cb, NULL);
}

static void gui_counter_dialog_async_cb(void *user_data)
{
    (void)user_data;

    gui_counter_dialog_t dialog = s_pending_dialog;
    s_pending_dialog = GUI_COUNTER_DIALOG_NONE;
    if (s_content == NULL || s_selected >= s_count) {
        return;
    }

    const char *name = s_list[s_selected].name;
    char text[GUI_COUNTER_TEXT_MAX];

    switch (dialog) {
    case GUI_COUNTER_DIALOG_HISTORY:
        gui_counter_clear_content();
        gui_counter_history_show(s_content, s_group, s_history, s_list, s_count, s_selected,
                                 gui_counter_history_back_cb);
        break;
    case GUI_COUNTER_DIALOG_CLEAR_HISTORY:
        snprintf(text, sizeof(text), "Clear the history of \"%s\"?", name);
        gui_confirm_dialog_show(text, gui_counter_clear_history_confirmed_cb, NULL);
        break;
    case GUI_COUNTER_DIALOG_RENAME:
        gui_text_input_show("Counter name", name, GUI_COUNTER_NAME_MAX, gui_counter_renamed_cb, NULL);
        break;
    case GUI_COUNTER_DIALOG_RESET:
        snprintf(text, sizeof(text), "Reset \"%s\" to 0?", name);
        gui_confirm_dialog_show(text, gui_counter_reset_confirmed_cb, NULL);
        break;
    case GUI_COUNTER_DIALOG_DELETE:
        snprintf(text, sizeof(text), "Delete \"%s\"?", name);
        gui_confirm_dialog_show(text, gui_counter_delete_confirmed_cb, NULL);
        break;
    case GUI_COUNTER_DIALOG_NONE:
        break;
    }
}

static void gui_counter_renamed_cb(const char *text, void *user_data)
{
    (void)user_data;
    if (s_selected < s_count && s_store->rename != NULL) {
        s_store->rename(s_list[s_selected].id, text);
    }
    gui_counter_reload();
}

static void gui_counter_reset_confirmed_cb(void *user_data)
{
    (void)user_data;
    if (s_selected < s_count) {
        uint8_t id = s_list[s_selected].id;
        int32_t before = 0;
        if (gui_counter_get_value(id, &before) && gui_counter_set_value(id, 0)) {
            gui_counter_record(id, -before);
        }
    }
}

static void gui_counter_delete_confirmed_cb(void *user_data)
{
    (void)user_data;
    if (s_selected < s_count && s_store->remove != NULL) {
        uint8_t id = s_list[s_selected].id;
        // The history goes with the counter, so that a counter added later with this id starts clean
        if (s_store->remove(id) && s_history != NULL && s_history->clear != NULL) {
            s_history->clear(id);
        }
    }
    // The card to the right moves into the deleted one's place and stays selected
    gui_counter_reload();
}

static void gui_counter_clear_history_confirmed_cb(void *user_data)
{
    (void)user_data;
    if (s_selected < s_count && s_history != NULL && s_history->clear != NULL) {
        s_history->clear(s_list[s_selected].id);
    }
}

/**
 * @brief B in the history view: back to the cards, with the counter shown last selected.
 */
static void gui_counter_history_back_cb(size_t index)
{
    s_selected = index;
    gui_counter_build();
}
