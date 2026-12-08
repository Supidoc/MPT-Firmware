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

/**
 * @brief Action of a footer button.
 */
typedef struct {
    gui_modal_action_cb_t cb;
    void *user_data;
} gui_modal_button_t;

struct gui_modal {
    lv_obj_t *box;
    lv_group_t *group;
    gui_modal_indev_backup_t indevs[GUI_MODAL_MAX_INDEVS];
    size_t indev_count;
    gui_modal_cancel_cb_t cancel_cb;
    void *cancel_user_data;
    gui_modal_action_cb_t primary_cb;
    void *primary_user_data;
    gui_modal_button_t buttons[GUI_MODAL_MAX_BUTTONS];
    size_t button_count;
    bool keep_open;
};

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_modal_cancel(gui_modal_t *modal);
static void gui_modal_field_key_cb(lv_event_t *e);
static void gui_modal_field_clicked_cb(lv_event_t *e);
static void gui_modal_button_key_cb(lv_event_t *e);
static void gui_modal_button_clicked_cb(lv_event_t *e);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

/** The open modal, or NULL. Only one modal can be open at a time. */
static gui_modal_t *s_open_modal = NULL;

/** Footer button style, shared: local styles would cost LVGL heap per button. */
static lv_style_t s_button_style;
static lv_style_t s_button_focused_style;
static bool s_styles_ready = false;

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

void gui_modal_add_field(gui_modal_t *modal, lv_obj_t *field)
{
    lv_obj_add_event_cb(field, gui_modal_field_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(field, gui_modal_field_clicked_cb, LV_EVENT_CLICKED, NULL);
    lv_group_add_obj(modal->group, field);
}

lv_obj_t *gui_modal_add_button(gui_modal_t *modal, const char *text, gui_modal_action_cb_t cb, void *user_data)
{
    if (modal->button_count >= GUI_MODAL_MAX_BUTTONS) {
        return NULL;
    }
    size_t index = modal->button_count++;
    modal->buttons[index] = (gui_modal_button_t) {
        .cb = cb, .user_data = user_data
    };

    if (!s_styles_ready) {
        // Narrower than the theme's buttons, so that five fit side by side
        lv_style_init(&s_button_style);
        lv_style_set_pad_hor(&s_button_style, GUI_DIALOG_BUTTON_PAD_HOR);
        lv_style_init(&s_button_focused_style);
        lv_style_set_border_color(&s_button_focused_style, lv_color_hex(GUI_COLOR_FOCUS));
        s_styles_ready = true;
    }

    lv_obj_t *btn = lv_msgbox_add_footer_button(modal->box, text);
    lv_obj_add_style(btn, &s_button_style, 0);
    lv_obj_add_style(btn, &s_button_focused_style, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(btn, gui_modal_button_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(btn, gui_modal_button_clicked_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)index);
    lv_group_add_obj(modal->group, btn);
    return btn;
}

void gui_modal_set_primary_cb(gui_modal_t *modal, gui_modal_action_cb_t cb, void *user_data)
{
    modal->primary_cb = cb;
    modal->primary_user_data = user_data;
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

    gui_modal_cancel(modal);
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

/**
 * @brief Cancel through the cancel callback; close directly without one (or if it did not close).
 */
static void gui_modal_cancel(gui_modal_t *modal)
{
    if (modal->cancel_cb != NULL) {
        modal->cancel_cb(modal->cancel_user_data);
    }
    if (s_open_modal == modal) {
        gui_modal_close(modal);
    }
}

/**
 * @brief B on a field cancels; the field handles the D-pad itself.
 */
static void gui_modal_field_key_cb(lv_event_t *e)
{
    if (lv_event_get_key(e) == LV_KEY_ESC && s_open_modal != NULL) {
        gui_modal_cancel(s_open_modal);
    }
}

/**
 * @brief A on a field (sent on release) runs the primary action.
 */
static void gui_modal_field_clicked_cb(lv_event_t *e)
{
    (void)e;
    gui_modal_t *modal = s_open_modal;
    if (modal != NULL && modal->primary_cb != NULL) {
        modal->primary_cb(modal->primary_user_data);
    }
}

/**
 * @brief B cancels; the D-pad moves between the buttons (and back to the fields).
 */
static void gui_modal_button_key_cb(lv_event_t *e)
{
    gui_modal_t *modal = s_open_modal;
    if (modal == NULL) {
        return;
    }

    switch (lv_event_get_key(e)) {
    case LV_KEY_ESC:
        gui_modal_cancel(modal);
        break;
    case LV_KEY_LEFT:
    case LV_KEY_UP:
        lv_group_focus_prev(modal->group);
        break;
    case LV_KEY_RIGHT:
    case LV_KEY_DOWN:
        lv_group_focus_next(modal->group);
        break;
    default:
        break;
    }
}

/**
 * @brief A on a footer button (sent on release) runs its action.
 */
static void gui_modal_button_clicked_cb(lv_event_t *e)
{
    gui_modal_t *modal = s_open_modal;
    size_t index = (size_t)(uintptr_t)lv_event_get_user_data(e);
    if (modal == NULL || index >= modal->button_count || modal->buttons[index].cb == NULL) {
        return;
    }
    modal->buttons[index].cb(modal->buttons[index].user_data);
}
