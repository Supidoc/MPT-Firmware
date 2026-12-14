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
static void gui_action_close(uintptr_t index);
static void gui_action_chosen_cb(void *user_data);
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
        lv_obj_t *btn = gui_modal_add_button(modal, actions[i], gui_action_chosen_cb, (void *)(uintptr_t)i);
        if (first == NULL) {
            first = btn;
        }
    }
    gui_modal_add_button(modal, "Cancel", gui_action_cancel_cb, NULL);

    // Tighter than the theme's padding: a smaller box is faster to draw and to uncover again
    lv_obj_set_style_pad_ver(lv_msgbox_get_content(box), GUI_DIALOG_PAD, 0);
    lv_obj_t *footer = lv_msgbox_get_footer(box);
    lv_obj_set_style_pad_ver(footer, GUI_DIALOG_PAD, 0);

    if (count + 1 > GUI_ACTION_DIALOG_ROW_MAX) {
        // Wrap into rows of buttons as high as in a single row (the footer has a fixed height
        // and the buttons fill it)
        lv_obj_update_layout(box);
        int32_t button_height = lv_obj_get_content_height(footer);
        lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_row(footer, GUI_DIALOG_PAD, 0);
        lv_obj_set_height(footer, LV_SIZE_CONTENT);
        for (uint32_t i = 0; i < lv_obj_get_child_count(footer); i++) {
            lv_obj_set_height(lv_obj_get_child(footer, (int32_t)i), button_height);
        }
    }

    gui_modal_show(modal, first);
    return true;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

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

static void gui_action_chosen_cb(void *user_data)
{
    gui_action_close((uintptr_t)user_data);
}

/**
 * @brief Cancel, B, or cancelled from outside (see gui_modal_cancel_open()): close without an action.
 */
static void gui_action_cancel_cb(void *user_data)
{
    (void)user_data;
    gui_action_close(GUI_ACTION_CANCEL);
}
