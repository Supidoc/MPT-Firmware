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
    }

    // Redirect every keypad to the modal so the widgets behind it can't be reached
    for (lv_indev_t *indev = lv_indev_get_next(NULL); indev != NULL; indev = lv_indev_get_next(indev)) {
        if (lv_indev_get_type(indev) != LV_INDEV_TYPE_KEYPAD || modal->indev_count >= GUI_MODAL_MAX_INDEVS) {
            continue;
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
