/************************************************************
 * @file    intro.c
 * @brief   First-boot introduction: three pages that teach the buttons
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "intro.h"
#include "gui_theme.h"
#include "keymap.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_INTRO_PAD 8
#define GUI_INTRO_TEXT_X (GUI_INTRO_PAD + GUI_KEYMAP_WIDTH + 2 * GUI_INTRO_PAD)

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief One page: the keys to highlight in the drawing and the text next to it.
 */
typedef struct {
    const char *title;    /**< Status bar title. */
    const char *heading;
    const char *text;
    uint32_t highlight;   /**< GUI_KEYMAP_* keys. */
} gui_intro_page_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_intro_create(lv_obj_t *content, lv_group_t *group);
static void gui_intro_destroy(void);
static void gui_intro_show_page(uint8_t page);
static void gui_intro_key_cb(lv_event_t *e);
static void gui_intro_page_async_cb(void *user_data);

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_app_t s_app = {
    .id = GUI_APP_INTRO,
    .name = "Welcome",
    .icon = LV_SYMBOL_HOME,
    .in_launcher = false,
    .create = gui_intro_create,
    .destroy = gui_intro_destroy,
    .on_menu = NULL,
};

static const gui_intro_page_t s_pages[GUI_INTRO_PAGE_COUNT] = {
    {
        "Welcome  1/3", "Welcome!",
        "This short tour shows\nthe buttons.\n\nPress A to continue.",
        0,
    },
    {
        "Welcome  2/3", "Move and confirm",
        "D-pad: move, change values\nA or D-pad center: confirm\nB: back\nHold B: home",
        GUI_KEYMAP_DPAD | GUI_KEYMAP_A | GUI_KEYMAP_B,
    },
    {
        "Welcome  3/3", "Home and options",
        "Select: home (all apps)\nStart: options of the screen\n\nPress A to start.",
        GUI_KEYMAP_SELECT | GUI_KEYMAP_START,
    },
};

static lv_obj_t *s_content = NULL;
static lv_obj_t *s_page_obj = NULL; /**< Focusable page; receives the keys. */
static lv_group_t *s_group = NULL;
static uint8_t s_page = 0;
static uint8_t s_next_page = 0;
static uint8_t s_return_app = GUI_APP_COUNTER;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

const gui_app_t *gui_intro_app(void)
{
    return &s_app;
}

void gui_intro_show(uint8_t return_app)
{
    s_return_app = return_app;
    gui_shell_launch(GUI_APP_INTRO);
}

void gui_intro_set_return_app(uint8_t return_app)
{
    s_return_app = return_app;
}

uint8_t gui_intro_get_page(void)
{
    return s_page;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static void gui_intro_create(lv_obj_t *content, lv_group_t *group)
{
    s_content = content;
    s_group = group;
    gui_intro_show_page(0);
}

/**
 * @brief Leaving the intro in any way counts as having seen it.
 */
static void gui_intro_destroy(void)
{
    lv_async_call_cancel(gui_intro_page_async_cb, NULL);
    s_content = NULL;
    s_page_obj = NULL;
    s_group = NULL;
    gui_shell_set_setting(GUI_SETTING_INTRO_DONE, 1);
}

/**
 * @brief Replace the content with a page: the button drawing on the left, the text on the right.
 */
static void gui_intro_show_page(uint8_t page)
{
    const gui_intro_page_t *p = &s_pages[page];
    s_page = page;

    lv_group_remove_all_objs(s_group);
    lv_obj_clean(s_content);

    s_page_obj = lv_obj_create(s_content);
    lv_obj_remove_style_all(s_page_obj);
    lv_obj_set_size(s_page_obj, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(s_page_obj, false);
    lv_obj_add_event_cb(s_page_obj, gui_intro_key_cb, LV_EVENT_KEY, NULL);
    lv_group_add_obj(s_group, s_page_obj);

    lv_obj_t *drawing = gui_keymap_create(s_page_obj, p->highlight);
    lv_obj_align(drawing, LV_ALIGN_LEFT_MID, GUI_INTRO_PAD, 0);

    lv_obj_t *heading = lv_label_create(s_page_obj);
    lv_obj_set_style_text_font(heading, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(GUI_COLOR_FOCUS), 0);
    lv_label_set_text_static(heading, p->heading);
    lv_obj_set_pos(heading, GUI_INTRO_TEXT_X, GUI_INTRO_PAD);

    lv_obj_t *text = lv_label_create(s_page_obj);
    lv_label_set_text_static(text, p->text);
    lv_obj_align_to(text, heading, LV_ALIGN_OUT_BOTTOM_LEFT, 0, GUI_INTRO_PAD / 2);

    gui_shell_set_title(p->title);
}

/**
 * @brief A / Right: next page (after the last: leave); B / Left: previous page (before the first:
 *        leave). The page is replaced asynchronously: the key is still being delivered to it.
 */
static void gui_intro_key_cb(lv_event_t *e)
{
    int32_t next = s_page;

    switch (lv_event_get_key(e)) {
    case LV_KEY_ENTER:
    case LV_KEY_RIGHT:
        next = s_page + 1;
        break;
    case LV_KEY_ESC:
    case LV_KEY_LEFT:
        next = s_page - 1;
        break;
    default:
        return;
    }

    if (next < 0 || next >= GUI_INTRO_PAGE_COUNT) {
        // Right before the first page / Left after the last only stop; A and B leave
        uint32_t key = lv_event_get_key(e);
        if (key == LV_KEY_ENTER || key == LV_KEY_ESC) {
            gui_shell_launch(s_return_app);
        }
        return;
    }

    s_next_page = (uint8_t)next;
    lv_async_call(gui_intro_page_async_cb, NULL);
}

static void gui_intro_page_async_cb(void *user_data)
{
    (void)user_data;
    if (s_content != NULL && s_next_page != s_page) {
        gui_intro_show_page(s_next_page);
    }
}
