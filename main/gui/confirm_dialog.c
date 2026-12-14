/************************************************************
 * @file    confirm_dialog.c
 * @brief   Modal Cancel/Yes confirmation dialog operated with the keypad
 * @author  dg
 * @date    07 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "confirm_dialog.h"
#include "lvgl.h"
#include "gui_theme.h"
#include "modal.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief State of the open dialog.
 */
typedef struct {
    gui_modal_t *modal;
    gui_confirm_cb_t on_confirm;
    void *user_data;
} gui_confirm_dialog_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_confirm_dialog_close(bool confirmed);
static void gui_confirm_yes_cb(void *user_data);
static void gui_confirm_cancel_cb(void *user_data);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

/** The open dialog. Only one modal can be open at a time, so one static state suffices. */
static gui_confirm_dialog_t s_dialog;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

bool gui_confirm_dialog_show(const char *text, gui_confirm_cb_t on_confirm, void *user_data)
{
    gui_modal_t *modal = gui_modal_create(GUI_DIALOG_WIDTH);
    if (modal == NULL) {
        return false;
    }

    s_dialog = (gui_confirm_dialog_t) {
        .modal = modal,
        .on_confirm = on_confirm,
        .user_data = user_data,
    };

    gui_modal_set_cancel_cb(modal, gui_confirm_cancel_cb, NULL);
    lv_msgbox_add_text(gui_modal_get_box(modal), text);
    // Cancel first and focused: these questions guard destructive actions
    lv_obj_t *btn_cancel = gui_modal_add_button(modal, "Cancel", gui_confirm_cancel_cb, NULL);
    gui_modal_add_button(modal, "Yes", gui_confirm_yes_cb, NULL);

    gui_modal_show(modal, btn_cancel);
    return true;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Close the dialog and, if confirmed, run the confirm callback.
 */
static void gui_confirm_dialog_close(bool confirmed)
{
    if (s_dialog.modal == NULL) {
        return;
    }

    gui_confirm_dialog_t dialog = s_dialog;
    s_dialog.modal = NULL;
    gui_modal_close(dialog.modal);

    if (confirmed && dialog.on_confirm != NULL) {
        dialog.on_confirm(dialog.user_data);
    }
}

static void gui_confirm_yes_cb(void *user_data)
{
    (void)user_data;
    gui_confirm_dialog_close(true);
}

/**
 * @brief Cancel, B, or cancelled from outside (see gui_modal_cancel_open()): close without confirming.
 */
static void gui_confirm_cancel_cb(void *user_data)
{
    (void)user_data;
    gui_confirm_dialog_close(false);
}
