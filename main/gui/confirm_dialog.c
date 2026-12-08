/************************************************************
 * @file    confirm_dialog.c
 * @brief   Modal Yes/No confirmation dialog operated with the keypad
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
static void gui_confirm_yes_cb(lv_event_t *e);
static void gui_confirm_no_cb(lv_event_t *e);
static void gui_confirm_key_cb(lv_event_t *e);
static void gui_confirm_cancel_cb(void *user_data);
static lv_obj_t *gui_confirm_add_button(const char *text, lv_event_cb_t clicked_cb);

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
    lv_obj_t *btn_no = gui_confirm_add_button("No", gui_confirm_no_cb);
    gui_confirm_add_button("Yes", gui_confirm_yes_cb);

    gui_modal_show(modal, btn_no);
    return true;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Create a footer button that is part of the dialog's focus group.
 */
static lv_obj_t *gui_confirm_add_button(const char *text, lv_event_cb_t clicked_cb)
{
    lv_obj_t *btn = lv_msgbox_add_footer_button(gui_modal_get_box(s_dialog.modal), text);
    lv_obj_set_style_border_color(btn, lv_color_hex(GUI_COLOR_FOCUS), LV_STATE_FOCUSED);
    lv_obj_add_event_cb(btn, clicked_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(btn, gui_confirm_key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(gui_modal_get_group(s_dialog.modal), btn);
    return btn;
}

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

static void gui_confirm_yes_cb(lv_event_t *e)
{
    (void)e;
    gui_confirm_dialog_close(true);
}

static void gui_confirm_no_cb(lv_event_t *e)
{
    (void)e;
    gui_confirm_dialog_close(false);
}

/**
 * @brief Esc cancels; arrow keys move between the two buttons.
 */
static void gui_confirm_key_cb(lv_event_t *e)
{
    uint32_t key = lv_event_get_key(e);
    lv_group_t *group = lv_obj_get_group(lv_event_get_target_obj(e));

    switch (key) {
    case LV_KEY_ESC:
        gui_confirm_dialog_close(false);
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
 * @brief Cancelled from outside (see gui_modal_cancel_open()): close as "No" would.
 */
static void gui_confirm_cancel_cb(void *user_data)
{
    (void)user_data;
    gui_confirm_dialog_close(false);
}
