/************************************************************
 * @file    action_dialog.c
 * @brief   Modal dialog offering a few actions as buttons, plus Cancel, operated with the keypad
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "action_dialog.h"
#include <stdint.h>
#include "lvgl.h"
#include "gui_theme.h"
#include "modal.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/

/** User data of the Cancel button. */
#define GUI_ACTION_CANCEL UINTPTR_MAX

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief State of the open dialog.
 */
typedef struct {
    gui_modal_t *modal;
    gui_action_cb_t on_action;
    void *user_data;
} gui_action_dialog_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static lv_obj_t *gui_action_add_button(const char *text, uintptr_t index);
static void gui_action_close(uintptr_t index);
static void gui_action_clicked_cb(lv_event_t *e);
static void gui_action_key_cb(lv_event_t *e);
static void gui_action_cancel_cb(void *user_data);

/*****************************
 *     Private Variables     *
 *****************************/

/** The open dialog. Only one modal can be open at a time, so one static state suffices. */
static gui_action_dialog_t s_dialog;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

bool gui_action_dialog_show(const char *title, const char *const *actions, size_t count,
                            gui_action_cb_t on_action, void *user_data)
{
    if (actions == NULL || count == 0 || count > GUI_ACTION_DIALOG_MAX_ACTIONS) {
        return false;
    }

    gui_modal_t *modal = gui_modal_create(GUI_ACTION_DIALOG_WIDTH);
    if (modal == NULL) {
        return false;
    }

    s_dialog = (gui_action_dialog_t) {
        .modal = modal,
        .on_action = on_action,
        .user_data = user_data,
    };
    gui_modal_set_cancel_cb(modal, gui_action_cancel_cb, NULL);

    lv_obj_t *box = gui_modal_get_box(modal);
    lv_msgbox_add_text(box, title);

    lv_obj_t *first = NULL;
    for (size_t i = 0; i < count; i++) {
        lv_obj_t *btn = gui_action_add_button(actions[i], i);
        if (first == NULL) {
            first = btn;
        }
    }
    gui_action_add_button("Cancel", GUI_ACTION_CANCEL);

    // Tighter than the theme's padding: a smaller box is faster to draw and to uncover again
    lv_obj_set_style_pad_ver(lv_msgbox_get_content(box), GUI_DIALOG_PAD, 0);
    lv_obj_set_style_pad_ver(lv_msgbox_get_footer(box), GUI_DIALOG_PAD, 0);

    gui_modal_show(modal, first);
    return true;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Create a footer button that is part of the dialog's focus group.
 */
static lv_obj_t *gui_action_add_button(const char *text, uintptr_t index)
{
    lv_obj_t *btn = lv_msgbox_add_footer_button(gui_modal_get_box(s_dialog.modal), text);
    lv_obj_set_style_border_color(btn, lv_color_hex(GUI_COLOR_FOCUS), LV_STATE_FOCUSED);
    lv_obj_add_event_cb(btn, gui_action_clicked_cb, LV_EVENT_CLICKED, (void *)index);
    lv_obj_add_event_cb(btn, gui_action_key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(gui_modal_get_group(s_dialog.modal), btn);
    return btn;
}

/**
 * @brief Close the dialog and, unless cancelled, report the chosen action.
 */
static void gui_action_close(uintptr_t index)
{
    if (s_dialog.modal == NULL) {
        return;
    }

    gui_action_dialog_t dialog = s_dialog;
    s_dialog.modal = NULL;
    gui_modal_close(dialog.modal);

    if (index != GUI_ACTION_CANCEL && dialog.on_action != NULL) {
        dialog.on_action((size_t)index, dialog.user_data);
    }
}

static void gui_action_clicked_cb(lv_event_t *e)
{
    gui_action_close((uintptr_t)lv_event_get_user_data(e));
}

/**
 * @brief Esc cancels; arrow keys move between the buttons.
 */
static void gui_action_key_cb(lv_event_t *e)
{
    lv_group_t *group = lv_obj_get_group(lv_event_get_target_obj(e));

    switch (lv_event_get_key(e)) {
    case LV_KEY_ESC:
        gui_action_close(GUI_ACTION_CANCEL);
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
 * @brief Cancelled from outside (see gui_modal_cancel_open()): close without an action.
 */
static void gui_action_cancel_cb(void *user_data)
{
    (void)user_data;
    gui_action_close(GUI_ACTION_CANCEL);
}
