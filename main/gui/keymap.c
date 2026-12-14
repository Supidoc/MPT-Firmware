/************************************************************
 * @file    keymap.c
 * @brief   Drawing of the device's buttons (Game Boy-like layout) for the intro and the help page
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "keymap.h"
#include "gui_theme.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_KEYMAP_RADIUS        12
#define GUI_KEYMAP_DPAD_X        12  /* left edge of the D-pad cross */
#define GUI_KEYMAP_DPAD_ARM      15  /* width of a D-pad arm */
#define GUI_KEYMAP_DPAD_SIZE     (3 * GUI_KEYMAP_DPAD_ARM)
#define GUI_KEYMAP_CENTER_SIZE   7
#define GUI_KEYMAP_PILL_WIDTH    22
#define GUI_KEYMAP_PILL_HEIGHT   8
#define GUI_KEYMAP_SELECT_X      78  /* center of the Select pill */
#define GUI_KEYMAP_START_X       118 /* center of the Start pill */
#define GUI_KEYMAP_PILL_Y        52
#define GUI_KEYMAP_ROUND_SIZE    22
#define GUI_KEYMAP_B_X           148 /* centers of B and A */
#define GUI_KEYMAP_B_Y           50
#define GUI_KEYMAP_A_X           170
#define GUI_KEYMAP_A_Y           32
#define GUI_KEYMAP_LABEL_GAP     2
#define GUI_KEYMAP_KEY_COLOR     0x5A6270
#define GUI_KEYMAP_BODY_COLOR    0x2A3140

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_keymap_init_styles(void);
static lv_obj_t *gui_keymap_key(lv_obj_t *parent, int32_t cx, int32_t cy, int32_t w, int32_t h, bool round, bool lit);
static void gui_keymap_label(lv_obj_t *parent, const char *text, lv_obj_t *below, bool inside);

/*****************************
 *     Private Variables     *
 *****************************/

/* Shared by all keys: local styles would cost LVGL heap per key */
static lv_style_t s_body_style;
static lv_style_t s_key_style;
static lv_style_t s_lit_style;
static lv_style_t s_round_style;
static lv_style_t s_label_style;
static bool s_styles_ready = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

lv_obj_t *gui_keymap_create(lv_obj_t *parent, uint32_t highlight)
{
    gui_keymap_init_styles();

    lv_obj_t *body = lv_obj_create(parent);
    lv_obj_remove_style_all(body);
    lv_obj_add_style(body, &s_body_style, 0);
    lv_obj_set_scrollable(body, false);

    // D-pad: a cross of two bars and the center press
    bool dpad = (highlight & GUI_KEYMAP_DPAD) != 0;
    int32_t dpad_cx = GUI_KEYMAP_DPAD_X + GUI_KEYMAP_DPAD_SIZE / 2;
    int32_t dpad_cy = GUI_KEYMAP_HEIGHT / 2 - 6;
    gui_keymap_key(body, dpad_cx, dpad_cy, GUI_KEYMAP_DPAD_SIZE, GUI_KEYMAP_DPAD_ARM, false, dpad);
    lv_obj_t *vbar = gui_keymap_key(body, dpad_cx, dpad_cy, GUI_KEYMAP_DPAD_ARM, GUI_KEYMAP_DPAD_SIZE, false, dpad);
    lv_obj_t *center = gui_keymap_key(body, dpad_cx, dpad_cy, GUI_KEYMAP_CENTER_SIZE, GUI_KEYMAP_CENTER_SIZE, true, false);
    lv_obj_set_style_bg_color(center, lv_color_hex(GUI_KEYMAP_BODY_COLOR), 0);
    gui_keymap_label(body, "D-pad", vbar, false);

    lv_obj_t *select = gui_keymap_key(body, GUI_KEYMAP_SELECT_X, GUI_KEYMAP_PILL_Y, GUI_KEYMAP_PILL_WIDTH,
                                      GUI_KEYMAP_PILL_HEIGHT, true, (highlight & GUI_KEYMAP_SELECT) != 0);
    gui_keymap_label(body, "Select", select, false);
    lv_obj_t *start = gui_keymap_key(body, GUI_KEYMAP_START_X, GUI_KEYMAP_PILL_Y, GUI_KEYMAP_PILL_WIDTH,
                                     GUI_KEYMAP_PILL_HEIGHT, true, (highlight & GUI_KEYMAP_START) != 0);
    gui_keymap_label(body, "Start", start, false);

    lv_obj_t *b = gui_keymap_key(body, GUI_KEYMAP_B_X, GUI_KEYMAP_B_Y, GUI_KEYMAP_ROUND_SIZE,
                                 GUI_KEYMAP_ROUND_SIZE, true, (highlight & GUI_KEYMAP_B) != 0);
    gui_keymap_label(b, "B", NULL, true);
    lv_obj_t *a = gui_keymap_key(body, GUI_KEYMAP_A_X, GUI_KEYMAP_A_Y, GUI_KEYMAP_ROUND_SIZE,
                                 GUI_KEYMAP_ROUND_SIZE, true, (highlight & GUI_KEYMAP_A) != 0);
    gui_keymap_label(a, "A", NULL, true);

    return body;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static void gui_keymap_init_styles(void)
{
    if (s_styles_ready) {
        return;
    }

    lv_style_init(&s_body_style);
    lv_style_set_size(&s_body_style, GUI_KEYMAP_WIDTH, GUI_KEYMAP_HEIGHT);
    lv_style_set_radius(&s_body_style, GUI_KEYMAP_RADIUS);
    lv_style_set_bg_color(&s_body_style, lv_color_hex(GUI_KEYMAP_BODY_COLOR));
    lv_style_set_bg_opa(&s_body_style, LV_OPA_COVER);

    lv_style_init(&s_key_style);
    lv_style_set_bg_color(&s_key_style, lv_color_hex(GUI_KEYMAP_KEY_COLOR));
    lv_style_set_bg_opa(&s_key_style, LV_OPA_COVER);
    lv_style_set_radius(&s_key_style, 2);

    lv_style_init(&s_lit_style);
    lv_style_set_bg_color(&s_lit_style, lv_color_hex(GUI_COLOR_FOCUS));

    lv_style_init(&s_round_style);
    lv_style_set_radius(&s_round_style, LV_RADIUS_CIRCLE);

    lv_style_init(&s_label_style);
    lv_style_set_text_color(&s_label_style, lv_color_white());
    lv_style_set_text_font(&s_label_style, &lv_font_montserrat_12);

    s_styles_ready = true;
}

/**
 * @brief Draw one key of the given size centered on (cx, cy) of the body.
 */
static lv_obj_t *gui_keymap_key(lv_obj_t *parent, int32_t cx, int32_t cy, int32_t w, int32_t h, bool round, bool lit)
{
    lv_obj_t *key = lv_obj_create(parent);
    lv_obj_remove_style_all(key);
    lv_obj_add_style(key, &s_key_style, 0);
    if (round) {
        lv_obj_add_style(key, &s_round_style, 0);
    }
    if (lit) {
        lv_obj_add_style(key, &s_lit_style, 0);
    }
    lv_obj_set_scrollable(key, false);
    lv_obj_set_size(key, w, h);
    lv_obj_set_pos(key, cx - w / 2, cy - h / 2);
    return key;
}

/**
 * @brief Label a key: inside it (centered) or below it.
 */
static void gui_keymap_label(lv_obj_t *parent, const char *text, lv_obj_t *below, bool inside)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_add_style(label, &s_label_style, 0);
    lv_label_set_text_static(label, text);
    if (inside) {
        lv_obj_center(label);
    } else {
        lv_obj_align_to(label, below, LV_ALIGN_OUT_BOTTOM_MID, 0, GUI_KEYMAP_LABEL_GAP);
    }
}
