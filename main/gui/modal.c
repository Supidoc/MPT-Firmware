/************************************************************
 * @file    modal.c
 * @brief   Shared plumbing for keypad-operated modal dialogs: a bordered box on the top layer
 *          that receives all keypad input while open and redraws only its own area
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "modal.h"
#include "gui_theme.h"
#include "input_group.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/

/** Maximum number of keypad input devices whose group is redirected while a modal is open. */
#define GUI_MODAL_MAX_INDEVS 4

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief Keypad input device and the group it used before the modal opened.
 */
typedef struct {
    lv_indev_t *indev;
    lv_group_t *group;
} gui_modal_indev_backup_t;

struct gui_modal {
    lv_obj_t *box;
    lv_group_t *group;
    gui_modal_indev_backup_t indevs[GUI_MODAL_MAX_INDEVS];
    size_t indev_count;
    gui_modal_cancel_cb_t cancel_cb;
    void *cancel_user_data;
    bool keep_open;
};

/*****************************************
 *     Private Function Declarations     *
 *****************************************/

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

/** The open modal, or NULL. Only one modal can be open at a time. */
static gui_modal_t *s_open_modal = NULL;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

gui_modal_t *gui_modal_create(int32_t width)
{
    if (s_open_modal != NULL) {
        return NULL;
    }

    gui_modal_t *modal = lv_malloc_zeroed(sizeof(*modal));
    if (modal == NULL) {
        return NULL;
    }

    modal->group = lv_group_create();
    lv_group_set_wrap(modal->group, true);

    // Directly on the top layer, without LVGL's dimmed full-screen backdrop: the backdrop forces
    // the whole screen to be re-rendered with alpha blending, which is slow on this display.
    // Modality comes from redirecting the keypads in gui_modal_show().
    modal->box = lv_msgbox_create(lv_layer_top());
    // Hidden while being built, so intermediate layouts don't invalidate the screen
    lv_obj_set_hidden(modal->box, true);
    lv_obj_set_width(modal->box, width);
    lv_obj_set_style_border_color(modal->box, lv_color_hex(GUI_COLOR_FOCUS), 0);
    lv_obj_set_style_border_width(modal->box, GUI_DIALOG_BORDER_WIDTH, 0);
    // The theme clips the children at the rounded corners, which renders the top and bottom
    // strips of the box through two temporary ARGB8888 layers of box width (~10 kB each)
    lv_obj_set_style_clip_corner(modal->box, false, 0);

    s_open_modal = modal;
    return modal;
}

lv_obj_t *gui_modal_get_box(gui_modal_t *modal)
{
    return modal->box;
}

lv_group_t *gui_modal_get_group(gui_modal_t *modal)
{
    return modal->group;
}

void gui_modal_show(gui_modal_t *modal, lv_obj_t *focus)
{
    if (focus != NULL) {
        lv_group_focus_obj(focus);
        // LVGL marks keypad focus (theme outline) only while a keypad event is being processed;
        // a dialog opened from lv_async_call() would otherwise show no focus at all
        lv_obj_add_state(focus, LV_STATE_FOCUS_KEY);
    }

    // Redirect every keypad to the modal so the widgets behind it can't be reached
    for (lv_indev_t *indev = gui_input_next_keypad(NULL); indev != NULL; indev = gui_input_next_keypad(indev)) {
        if (modal->indev_count >= GUI_MODAL_MAX_INDEVS) {
            break;
        }
        modal->indevs[modal->indev_count++] = (gui_modal_indev_backup_t) {
            .indev = indev,
            .group = lv_indev_get_group(indev),
        };
        lv_indev_set_group(indev, modal->group);
    }

    // Resolve the flex layout now (it passes through full-screen-height sizes) and center,
    // so that unhiding invalidates only the final box area
    lv_obj_update_layout(modal->box);
    lv_obj_center(modal->box);
    lv_obj_set_hidden(modal->box, false);
}

void gui_modal_set_cancel_cb(gui_modal_t *modal, gui_modal_cancel_cb_t cb, void *user_data)
{
    modal->cancel_cb = cb;
    modal->cancel_user_data = user_data;
}

void gui_modal_set_keep_open(gui_modal_t *modal, bool keep_open)
{
    modal->keep_open = keep_open;
}

bool gui_modal_is_open(void)
{
    return s_open_modal != NULL;
}

bool gui_modal_cancel_open(void)
{
    gui_modal_t *modal = s_open_modal;
    if (modal == NULL) {
        return true;
    }
    if (modal->keep_open) {
        return false;
    }

    if (modal->cancel_cb != NULL) {
        modal->cancel_cb(modal->cancel_user_data);
    }
    // Without a callback, or if the callback did not close it
    if (s_open_modal == modal) {
        gui_modal_close(modal);
    }
    return true;
}

void gui_modal_close(gui_modal_t *modal)
{
    if (modal == NULL) {
        return;
    }

    for (size_t i = 0; i < modal->indev_count; i++) {
        lv_indev_set_group(modal->indevs[i].indev, modal->indevs[i].group);
    }

    // Async: this is usually called from an event of one of the box's own widgets
    lv_msgbox_close_async(modal->box);
    lv_group_delete(modal->group);

    if (s_open_modal == modal) {
        s_open_modal = NULL;
    }
    lv_free(modal);
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/
