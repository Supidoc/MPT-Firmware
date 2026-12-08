/************************************************************
 * @file    home.c
 * @brief   Home screen: launcher with one tile per app
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "home.h"
#include "gui_theme.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_HOME_ICON_Y -8 /* icon above the tile's center, name below it */

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_home_create(lv_obj_t *content, lv_group_t *group);
static void gui_home_destroy(void);
static void gui_home_init_styles(void);
static lv_obj_t *gui_home_create_tile(lv_obj_t *parent, const gui_app_t *app, size_t index);
static void gui_home_focus(int32_t index);
static void gui_home_key_cb(lv_event_t *e);
static void gui_home_clicked_cb(lv_event_t *e);

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_app_t s_app = {
    .id = GUI_APP_HOME,
    .name = "Home",
    .icon = LV_SYMBOL_HOME,
    .in_launcher = false,
    .create = gui_home_create,
    .destroy = gui_home_destroy,
    .on_menu = NULL,
};

static lv_obj_t *s_tiles[GUI_SHELL_MAX_APPS];
static size_t s_tile_count = 0;

/* Shared by all tiles: local styles would cost LVGL heap per tile */
static lv_style_t s_tile_style;
static lv_style_t s_tile_focused_style;
static lv_style_t s_icon_style;
static lv_style_t s_name_style;
static bool s_styles_ready = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

const gui_app_t *gui_home_app(void)
{
    return &s_app;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static void gui_home_create(lv_obj_t *content, lv_group_t *group)
{
    gui_home_init_styles();

    size_t count = 0;
    for (size_t i = 0; gui_shell_get_app(i) != NULL; i++) {
        count += gui_shell_get_app(i)->in_launcher ? 1 : 0;
    }

    // Row-major grid of GUI_HOME_COLUMNS columns; a single row is centered
    lv_obj_t *grid = lv_obj_create(content);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, GUI_HOME_COLUMNS * GUI_HOME_TILE_WIDTH + (GUI_HOME_COLUMNS - 1) * GUI_HOME_TILE_GAP,
                    LV_PCT(100));
    lv_obj_center(grid);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, count < GUI_HOME_COLUMNS ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(grid, GUI_HOME_TILE_GAP, 0);
    lv_obj_set_style_pad_row(grid, GUI_HOME_TILE_GAP, 0);
    lv_obj_set_scrollable(grid, false);

    s_tile_count = 0;
    int32_t focus = 0;
    for (size_t i = 0; gui_shell_get_app(i) != NULL; i++) {
        const gui_app_t *app = gui_shell_get_app(i);
        if (!app->in_launcher) {
            continue;
        }
        if (app->id == gui_shell_get_previous_app()) {
            focus = (int32_t)s_tile_count;
        }
        lv_obj_t *tile = gui_home_create_tile(grid, app, s_tile_count);
        lv_group_add_obj(group, tile);
        s_tiles[s_tile_count++] = tile;
    }

    gui_home_focus(focus);
}

static void gui_home_destroy(void)
{
    s_tile_count = 0;
}

static void gui_home_init_styles(void)
{
    if (s_styles_ready) {
        return;
    }

    // The border is always there, only its opacity changes: a changing border width would move the
    // tile's content
    lv_style_init(&s_tile_style);
    lv_style_set_size(&s_tile_style, GUI_HOME_TILE_WIDTH, GUI_HOME_TILE_HEIGHT);
    lv_style_set_radius(&s_tile_style, GUI_HOME_TILE_RADIUS);
    lv_style_set_bg_color(&s_tile_style, lv_color_hex(GUI_COLOR_CARD_BG));
    lv_style_set_bg_opa(&s_tile_style, LV_OPA_COVER);
    lv_style_set_border_width(&s_tile_style, GUI_FOCUS_BORDER_WIDTH);
    lv_style_set_border_color(&s_tile_style, lv_color_hex(GUI_COLOR_FOCUS));
    lv_style_set_border_opa(&s_tile_style, LV_OPA_TRANSP);
    lv_style_set_text_color(&s_tile_style, lv_color_white());

    lv_style_init(&s_tile_focused_style);
    lv_style_set_border_opa(&s_tile_focused_style, LV_OPA_COVER);

    lv_style_init(&s_icon_style);
    lv_style_set_text_font(&s_icon_style, &lv_font_montserrat_32);
    lv_style_set_align(&s_icon_style, LV_ALIGN_CENTER);
    lv_style_set_y(&s_icon_style, GUI_HOME_ICON_Y);

    lv_style_init(&s_name_style);
    lv_style_set_text_font(&s_name_style, &lv_font_montserrat_14);
    lv_style_set_align(&s_name_style, LV_ALIGN_BOTTOM_MID);
    lv_style_set_y(&s_name_style, -GUI_PANEL_PADDING);

    s_styles_ready = true;
}

/**
 * @brief Create a tile: the app's icon and, below it, its name.
 */
static lv_obj_t *gui_home_create_tile(lv_obj_t *parent, const gui_app_t *app, size_t index)
{
    lv_obj_t *tile = lv_obj_create(parent);
    lv_obj_remove_style_all(tile);
    lv_obj_add_style(tile, &s_tile_style, 0);
    lv_obj_add_style(tile, &s_tile_focused_style, LV_STATE_FOCUSED);
    lv_obj_set_scrollable(tile, false);
    lv_obj_set_scroll_on_focus(tile, false);
    lv_obj_set_user_data(tile, (void *)(uintptr_t)index);
    lv_obj_add_event_cb(tile, gui_home_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(tile, gui_home_clicked_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)app->id);

    lv_obj_t *icon = lv_label_create(tile);
    lv_obj_add_style(icon, &s_icon_style, 0);
    lv_label_set_text_static(icon, app->icon != NULL ? app->icon : "");

    lv_obj_t *name = lv_label_create(tile);
    lv_obj_add_style(name, &s_name_style, 0);
    lv_label_set_text_static(name, app->name);

    return tile;
}

static void gui_home_focus(int32_t index)
{
    if (index >= 0 && (size_t)index < s_tile_count) {
        lv_group_focus_obj(s_tiles[index]);
    }
}

/**
 * @brief The D-pad moves through the grid; it stops at the edges.
 */
static void gui_home_key_cb(lv_event_t *e)
{
    int32_t index = (int32_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_current_target_obj(e));

    switch (lv_event_get_key(e)) {
    case LV_KEY_LEFT:
        gui_home_focus(index - 1);
        break;
    case LV_KEY_RIGHT:
        gui_home_focus(index + 1);
        break;
    case LV_KEY_UP:
        gui_home_focus(index - GUI_HOME_COLUMNS);
        break;
    case LV_KEY_DOWN:
        // Down from a row above a shorter last row lands on that row's last tile
        if (index + GUI_HOME_COLUMNS < (int32_t)s_tile_count) {
            gui_home_focus(index + GUI_HOME_COLUMNS);
        } else if (index / GUI_HOME_COLUMNS < ((int32_t)s_tile_count - 1) / GUI_HOME_COLUMNS) {
            gui_home_focus((int32_t)s_tile_count - 1);
        }
        break;
    default:
        break;
    }
}

static void gui_home_clicked_cb(lv_event_t *e)
{
    gui_shell_launch((uint8_t)(uintptr_t)lv_event_get_user_data(e));
}
