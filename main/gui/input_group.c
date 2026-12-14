/************************************************************
 * @file    input_group.c
 * @brief   Helpers for moving the keypad input devices between focus groups
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "input_group.h"

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

lv_indev_t *gui_input_next_keypad(lv_indev_t *indev)
{
    do {
        indev = lv_indev_get_next(indev);
    } while (indev != NULL && lv_indev_get_type(indev) != LV_INDEV_TYPE_KEYPAD);

    return indev;
}

void gui_input_set_group(lv_group_t *group)
{
    for (lv_indev_t *indev = gui_input_next_keypad(NULL); indev != NULL; indev = gui_input_next_keypad(indev)) {
        lv_indev_set_group(indev, group);
    }
}

void gui_input_wait_release(void)
{
    for (lv_indev_t *indev = gui_input_next_keypad(NULL); indev != NULL; indev = gui_input_next_keypad(indev)) {
        if (lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED) {
            lv_indev_wait_release(indev);
        }
    }
}
