/************************************************************
 * @file    option_row.c
 * @brief   Keypad-operated settings row: a label and a value picked from a fixed list of choices
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "option_row.h"
#include "gui_theme.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_OPTION_ROW_PAD_HOR 8
#define GUI_OPTION_ROW_RADIUS 4

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief State of one row, owned by the row object and freed with it.
 */
typedef struct {
    const gui_option_t *options;
    size_t count;
    size_t selected;
    lv_obj_t *value_label;
    gui_option_changed_cb_t on_change;
    void *user_data;
} gui_option_row_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_option_row_init_styles(void);
static void gui_option_row_update(gui_option_row_t *state);
static void gui_option_row_key_cb(lv_event_t *e);
static void gui_option_row_delete_cb(lv_event_t *e);

/*****************************
 *     Private Variables     *
 *****************************/

/** Shared by all rows: local styles would cost LVGL heap per row. */
static lv_style_t s_row_style;
static lv_style_t s_row_focused_style;
static bool s_styles_ready = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

lv_obj_t *gui_option_row_create(lv_obj_t *parent, lv_group_t *group, const char *label,
                                const gui_option_t *options, size_t count, int32_t value,
                                gui_option_changed_cb_t on_change, void *user_data)
{
    if (options == NULL || count == 0) {
        return NULL;
    }

    gui_option_row_t *state = lv_malloc_zeroed(sizeof(*state));
    if (state == NULL) {
        return NULL;
    }
    *state = (gui_option_row_t) {
        .options = options,
        .count = count,
        .selected = gui_option_find_nearest(options, count, value),
        .on_change = on_change,
        .user_data = user_data,
    };

    gui_option_row_init_styles();

    // Without theme styles: the focused row is filled with the focus color instead of outlined
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_add_style(row, &s_row_style, 0);
    lv_obj_add_style(row, &s_row_focused_style, LV_STATE_FOCUSED);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_scroll_on_focus(row, false);
    lv_obj_set_user_data(row, state);
    lv_obj_add_event_cb(row, gui_option_row_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(row, gui_option_row_delete_cb, LV_EVENT_DELETE, NULL);

    lv_obj_t *name = lv_label_create(row);
    lv_label_set_text_static(name, label);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);

    state->value_label = lv_label_create(row);
    lv_obj_set_width(state->value_label, GUI_OPTION_VALUE_WIDTH);
    lv_obj_set_style_text_align(state->value_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(state->value_label, LV_ALIGN_RIGHT_MID, 0, 0);
    gui_option_row_update(state);

    if (group != NULL) {
        lv_group_add_obj(group, row);
    }
    return row;
}

int32_t gui_option_row_get_value(lv_obj_t *row)
{
    gui_option_row_t *state = lv_obj_get_user_data(row);
    return state->options[state->selected].value;
}

size_t gui_option_find_nearest(const gui_option_t *options, size_t count, int32_t value)
{
    size_t best = 0;
    int64_t best_diff = INT64_MAX;

    for (size_t i = 0; i < count; i++) {
        int64_t diff = (int64_t)options[i].value - value;
        if (diff < 0) {
            diff = -diff;
        }
        if (diff < best_diff) {
            best = i;
            best_diff = diff;
        }
    }
    return best;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static void gui_option_row_init_styles(void)
{
    if (s_styles_ready) {
        return;
    }

    lv_style_init(&s_row_style);
    lv_style_set_width(&s_row_style, LV_PCT(100));
    lv_style_set_height(&s_row_style, GUI_OPTION_ROW_HEIGHT);
    lv_style_set_pad_hor(&s_row_style, GUI_OPTION_ROW_PAD_HOR);
    lv_style_set_radius(&s_row_style, GUI_OPTION_ROW_RADIUS);
    lv_style_set_bg_color(&s_row_style, lv_color_hex(GUI_COLOR_FOCUS));

    lv_style_init(&s_row_focused_style);
    lv_style_set_bg_opa(&s_row_focused_style, LV_OPA_COVER);

    s_styles_ready = true;
}

/**
 * @brief Show the selected choice, with arrows only towards the directions that have more choices.
 */
static void gui_option_row_update(gui_option_row_t *state)
{
    bool has_prev = state->selected > 0;
    bool has_next = state->selected + 1 < state->count;

    lv_label_set_text_fmt(state->value_label, "%s  %s  %s",
                          has_prev ? LV_SYMBOL_LEFT : "",
                          state->options[state->selected].text,
                          has_next ? LV_SYMBOL_RIGHT : "   ");
}

/**
 * @brief Left/Right change the choice, Up/Down move the focus.
 */
static void gui_option_row_key_cb(lv_event_t *e)
{
    lv_obj_t *row = lv_event_get_current_target_obj(e);
    gui_option_row_t *state = lv_obj_get_user_data(row);
    size_t selected = state->selected;

    switch (lv_event_get_key(e)) {
    case LV_KEY_LEFT:
        if (selected > 0) {
            selected--;
        }
        break;
    case LV_KEY_RIGHT:
        if (selected + 1 < state->count) {
            selected++;
        }
        break;
    case LV_KEY_UP:
        lv_group_focus_prev(lv_obj_get_group(row));
        return;
    case LV_KEY_DOWN:
        lv_group_focus_next(lv_obj_get_group(row));
        return;
    default:
        return;
    }

    if (selected == state->selected) {
        return;
    }
    state->selected = selected;
    gui_option_row_update(state);
    if (state->on_change != NULL) {
        state->on_change(state->options[selected].value, state->user_data);
    }
}

static void gui_option_row_delete_cb(lv_event_t *e)
{
    lv_obj_t *row = lv_event_get_current_target_obj(e);
    lv_free(lv_obj_get_user_data(row));
    lv_obj_set_user_data(row, NULL);
}
