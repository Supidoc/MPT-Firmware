/************************************************************
 * @file    text_input_dialog.c
 * @brief   Modal dialog for entering a short text with the keypad (character wheel)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "text_input_dialog.h"
#include <string.h>
#include "lvgl.h"
#include "gui_theme.h"
#include "modal.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_TEXT_INPUT_CHARSET_LEN (sizeof(GUI_TEXT_INPUT_CHARSET) - 1)
#define GUI_TEXT_INPUT_CELL_RADIUS 3

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief State of the open dialog.
 */
typedef struct {
    gui_modal_t *modal;
    gui_text_input_done_cb_t on_done;
    void *user_data;
    size_t max_len;
    size_t cursor;
    char text[GUI_TEXT_INPUT_MAX_LEN + 1]; /**< Always max_len characters, padded with spaces. */
    lv_obj_t *cells_row;                   /**< Focusable container of the cells. */
    lv_obj_t *cells[GUI_TEXT_INPUT_MAX_LEN];
    lv_obj_t *btn_save;
    bool save_refused;                     /**< The Save button currently reads "Name?". */
} gui_text_input_dialog_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_text_input_create_cells(lv_obj_t *parent);
static lv_obj_t *gui_text_input_add_button(const char *text, lv_event_cb_t clicked_cb);
static void gui_text_input_update_cell(size_t index);
static void gui_text_input_step_char(int32_t delta);
static void gui_text_input_move_cursor(int32_t delta);
static void gui_text_input_show_cursor(bool show);
static void gui_text_input_close(void);
static void gui_text_input_save_cb(lv_event_t *e);
static void gui_text_input_cancel_cb(lv_event_t *e);
static void gui_text_input_cells_key_cb(lv_event_t *e);
static void gui_text_input_cells_focus_cb(lv_event_t *e);
static void gui_text_input_button_key_cb(lv_event_t *e);
static void gui_text_input_modal_cancel_cb(void *user_data);

/*****************************
 *     Private Variables     *
 *****************************/

static const char s_charset[] = GUI_TEXT_INPUT_CHARSET;

/** The open dialog. Only one modal can be open at a time, so one static state suffices. */
static gui_text_input_dialog_t s_dialog;

static lv_style_t s_cell_style;
static lv_style_t s_cursor_style; /**< Cursor cell while the cells have the focus. */
static bool s_styles_ready = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

bool gui_text_input_show(const char *title, const char *initial, size_t max_len,
                         gui_text_input_done_cb_t on_done, void *user_data)
{
    max_len = LV_CLAMP(1, max_len, GUI_TEXT_INPUT_MAX_LEN);

    gui_modal_t *modal = gui_modal_create(GUI_TEXT_INPUT_DIALOG_WIDTH);
    if (modal == NULL) {
        return false;
    }

    s_dialog = (gui_text_input_dialog_t) {
        .modal = modal,
        .on_done = on_done,
        .user_data = user_data,
        .max_len = max_len,
    };
    gui_modal_set_cancel_cb(modal, gui_text_input_modal_cancel_cb, NULL);

    memset(s_dialog.text, ' ', max_len);
    s_dialog.text[max_len] = '\0';
    if (initial != NULL) {
        size_t len = strlen(initial);
        memcpy(s_dialog.text, initial, LV_MIN(len, max_len));
    }

    // No msgbox header bar: it would make the dialog fill the whole 142 px screen height
    lv_obj_t *box = gui_modal_get_box(modal);
    lv_obj_t *content = lv_msgbox_get_content(box);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(content, GUI_TEXT_CELL_GAP, 0);
    lv_msgbox_add_text(box, title);
    gui_text_input_create_cells(content);

    gui_text_input_add_button("Cancel", gui_text_input_cancel_cb);
    s_dialog.btn_save = gui_text_input_add_button("Save", gui_text_input_save_cb);

    // Tighter than the theme's padding: a smaller box is faster to draw and to uncover again
    lv_obj_set_style_pad_ver(content, GUI_DIALOG_PAD, 0);
    lv_obj_set_style_pad_ver(lv_msgbox_get_footer(box), GUI_DIALOG_PAD, 0);

    gui_modal_show(modal, s_dialog.cells_row);
    return true;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Create the focusable row of character cells. Only the row is in the focus group; the
 *        cursor is shown by highlighting one cell while the row is focused.
 */
static void gui_text_input_create_cells(lv_obj_t *parent)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, GUI_TEXT_CELL_GAP, 0);
    lv_obj_set_scrollable(row, false);
    lv_obj_add_event_cb(row, gui_text_input_cells_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(row, gui_text_input_cells_focus_cb, LV_EVENT_FOCUSED, NULL);
    lv_obj_add_event_cb(row, gui_text_input_cells_focus_cb, LV_EVENT_DEFOCUSED, NULL);
    lv_group_add_obj(gui_modal_get_group(s_dialog.modal), row);
    s_dialog.cells_row = row;

    // Shared styles: per-cell local styles would cost several kB of LVGL heap for 12 cells
    if (!s_styles_ready) {
        const lv_font_t *font = &lv_font_montserrat_18;
        int32_t pad_top = (GUI_TEXT_CELL_HEIGHT - lv_font_get_line_height(font)) / 2;

        lv_style_init(&s_cell_style);
        lv_style_set_size(&s_cell_style, GUI_TEXT_CELL_WIDTH, GUI_TEXT_CELL_HEIGHT);
        lv_style_set_text_font(&s_cell_style, font);
        lv_style_set_text_align(&s_cell_style, LV_TEXT_ALIGN_CENTER);
        lv_style_set_pad_top(&s_cell_style, LV_MAX(pad_top, 0));
        lv_style_set_radius(&s_cell_style, GUI_TEXT_INPUT_CELL_RADIUS);
        lv_style_set_bg_opa(&s_cell_style, LV_OPA_COVER);
        lv_style_set_bg_color(&s_cell_style, lv_color_hex(GUI_COLOR_FIELD_BG));

        lv_style_init(&s_cursor_style);
        lv_style_set_bg_color(&s_cursor_style, lv_color_hex(GUI_COLOR_FOCUS));
        s_styles_ready = true;
    }

    for (size_t i = 0; i < s_dialog.max_len; i++) {
        // A label draws its own background, so a cell needs no extra container
        lv_obj_t *cell = lv_label_create(row);
        lv_obj_add_style(cell, &s_cell_style, 0);
        lv_obj_add_style(cell, &s_cursor_style, LV_STATE_CHECKED);
        s_dialog.cells[i] = cell;
        gui_text_input_update_cell(i);
    }
}

/**
 * @brief Create a footer button that is part of the dialog's focus group.
 */
static lv_obj_t *gui_text_input_add_button(const char *text, lv_event_cb_t clicked_cb)
{
    lv_obj_t *btn = lv_msgbox_add_footer_button(gui_modal_get_box(s_dialog.modal), text);
    lv_obj_set_style_border_color(btn, lv_color_hex(GUI_COLOR_FOCUS), LV_STATE_FOCUSED);
    lv_obj_add_event_cb(btn, clicked_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(btn, gui_text_input_button_key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(gui_modal_get_group(s_dialog.modal), btn);
    return btn;
}

static void gui_text_input_update_cell(size_t index)
{
    char text[2] = { s_dialog.text[index], '\0' };
    lv_label_set_text(s_dialog.cells[index], text);
}

/**
 * @brief Replace the character at the cursor with the one delta places further in the charset,
 *        wrapping around. A character outside the charset counts as being before its start.
 */
static void gui_text_input_step_char(int32_t delta)
{
    char *c = &s_dialog.text[s_dialog.cursor];
    const char *found = *c != '\0' ? strchr(s_charset, *c) : NULL;
    int32_t index = found != NULL ? (int32_t)(found - s_charset) : (delta > 0 ? -1 : 0);

    index = (index + delta) % (int32_t)GUI_TEXT_INPUT_CHARSET_LEN;
    if (index < 0) {
        index += (int32_t)GUI_TEXT_INPUT_CHARSET_LEN;
    }
    *c = s_charset[index];
    gui_text_input_update_cell(s_dialog.cursor);

    if (s_dialog.save_refused) {
        s_dialog.save_refused = false;
        lv_label_set_text_static(lv_obj_get_child(s_dialog.btn_save, 0), "Save");
    }
}

/**
 * @brief Move the cursor by delta cells, stopping at the first and last cell.
 */
static void gui_text_input_move_cursor(int32_t delta)
{
    int32_t cursor = LV_CLAMP(0, (int32_t)s_dialog.cursor + delta, (int32_t)s_dialog.max_len - 1);
    if ((size_t)cursor == s_dialog.cursor) {
        return;
    }

    gui_text_input_show_cursor(false);
    s_dialog.cursor = (size_t)cursor;
    gui_text_input_show_cursor(true);
}

static void gui_text_input_show_cursor(bool show)
{
    lv_obj_set_state(s_dialog.cells[s_dialog.cursor], LV_STATE_CHECKED, show);
}

static void gui_text_input_close(void)
{
    if (s_dialog.modal == NULL) {
        return;
    }
    gui_modal_t *modal = s_dialog.modal;
    s_dialog.modal = NULL;
    gui_modal_close(modal);
}

/**
 * @brief Remove trailing spaces and, if anything is left, close and report the text.
 */
static void gui_text_input_save_cb(lv_event_t *e)
{
    (void)e;
    if (s_dialog.modal == NULL) {
        return;
    }

    char text[GUI_TEXT_INPUT_MAX_LEN + 1];
    size_t len = s_dialog.max_len;
    while (len > 0 && s_dialog.text[len - 1] == ' ') {
        len--;
    }
    if (len == 0) {
        s_dialog.save_refused = true;
        lv_label_set_text_static(lv_obj_get_child(s_dialog.btn_save, 0), "Name?");
        return;
    }
    memcpy(text, s_dialog.text, len);
    text[len] = '\0';

    gui_text_input_done_cb_t on_done = s_dialog.on_done;
    void *user_data = s_dialog.user_data;
    gui_text_input_close();
    if (on_done != NULL) {
        on_done(text, user_data);
    }
}

static void gui_text_input_cancel_cb(lv_event_t *e)
{
    (void)e;
    gui_text_input_close();
}

/**
 * @brief Up/Down change the character, Left/Right move the cursor (past the first or last cell
 *        to the buttons), Esc cancels. Enter is not used for moving:
 *        LVGL sends the click on key release to whatever is focused then, e.g. Save.
 */
static void gui_text_input_cells_key_cb(lv_event_t *e)
{
    switch (lv_event_get_key(e)) {
    case LV_KEY_UP:
        gui_text_input_step_char(1);
        break;
    case LV_KEY_DOWN:
        gui_text_input_step_char(-1);
        break;
    case LV_KEY_LEFT:
        if (s_dialog.cursor == 0) {
            lv_group_focus_prev(gui_modal_get_group(s_dialog.modal));
        } else {
            gui_text_input_move_cursor(-1);
        }
        break;
    case LV_KEY_RIGHT:
        if (s_dialog.cursor + 1 >= s_dialog.max_len) {
            lv_group_focus_next(gui_modal_get_group(s_dialog.modal));
        } else {
            gui_text_input_move_cursor(1);
        }
        break;
    case LV_KEY_ESC:
        gui_text_input_close();
        break;
    default:
        break;
    }
}

/**
 * @brief The cursor cell is highlighted only while the cells have the focus.
 */
static void gui_text_input_cells_focus_cb(lv_event_t *e)
{
    gui_text_input_show_cursor(lv_event_get_code(e) == LV_EVENT_FOCUSED);
}

/**
 * @brief Esc cancels; arrow keys move between the footer buttons and back to the cells.
 */
static void gui_text_input_button_key_cb(lv_event_t *e)
{
    lv_group_t *group = gui_modal_get_group(s_dialog.modal);

    switch (lv_event_get_key(e)) {
    case LV_KEY_ESC:
        gui_text_input_close();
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
static void gui_text_input_modal_cancel_cb(void *user_data)
{
    (void)user_data;
    gui_text_input_close();
}
