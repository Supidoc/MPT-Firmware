/************************************************************
 * @file    gui_theme.h
 * @brief   Shared GUI sizes and colors
 * @author  dg
 * @date    07 Dec 2026
 ************************************************************/

#pragma once

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/* Layout */
#define GUI_SCREEN_WIDTH 428
#define GUI_STATUS_BAR_HEIGHT 20
#define GUI_COUNTER_PANEL_WIDTH 400
#define GUI_COUNTER_PANEL_HEIGHT 118 /* fills the area below the status bar */
#define GUI_COUNTER_WIDTH 100
#define GUI_COUNTER_HEIGHT 100
#define GUI_COUNTER_RADIUS 4 /* small: the straight focus frame edges cover the corners */
#define GUI_PANEL_PADDING 8
#define GUI_COUNTER_PANEL_PAD_VER 4
#define GUI_DIALOG_WIDTH 260
#define GUI_DIALOG_BORDER_WIDTH 2
#define GUI_DIALOG_PAD 4 /* vertical padding of compact dialogs */
#define GUI_STATUS_BAR_GAP 8 /* between the charging icon and the battery */
#define GUI_STATUS_BAR_TITLE_WIDTH 130 /* ends before the centered clock */
#define GUI_CONTENT_HEIGHT 122 /* app area below the status bar */
#define GUI_COUNTERS_VISIBLE 3 /* cards fully visible at once */
#define GUI_COUNTER_GAP 14      /* between cards */
#define GUI_COUNTER_PEEK 22     /* visible strip of the next hidden card at each edge */
#define GUI_COUNTER_SLIDE_MS 150 /* slide animation when the visible cards change */
#define GUI_COUNTER_ROW_WIDTH (2 * GUI_COUNTER_PEEK + GUI_COUNTERS_VISIBLE * GUI_COUNTER_WIDTH + 4 * GUI_COUNTER_GAP)
#define GUI_COUNTER_STACK_MAX 2     /* strips for further hidden cards per side */
#define GUI_COUNTER_STACK_STEP 5    /* strip width */
#define GUI_COUNTER_STACK_SHRINK 6  /* each strip is this much shorter at top and bottom */
#define GUI_COUNTER_STACK_DARKEN 30 /* darkening per strip (0..255), stays visible on the background */
#define GUI_SET_TIME_DIALOG_WIDTH 300
#define GUI_SET_TIME_DIALOG_PAD 4
#define GUI_TIME_FIELD_WIDTH 34
#define GUI_TIME_YEAR_FIELD_WIDTH 56
#define GUI_TIME_FIELD_HEIGHT 30
#define GUI_TIME_FIELD_GAP 2
#define GUI_TIME_DATE_GAP 16 /* extra space between time and date */
#define GUI_SETTINGS_TITLE_HEIGHT 20 /* title bar of the settings screen, like the status bar */
#define GUI_SETTINGS_PAD 4
#define GUI_SETTINGS_ITEM_HEIGHT 26 /* list entries: 4 fit below the title bar without scrolling */
#define GUI_SETTINGS_SCROLLBAR_WIDTH 3
#define GUI_OPTION_ROW_HEIGHT 30
#define GUI_OPTION_VALUE_WIDTH 130
#define GUI_BATTERY_NAME_WIDTH 76
#define GUI_BATTERY_ROW_HEIGHT 26
#define GUI_ACTION_DIALOG_WIDTH 416 /* five buttons side by side */
#define GUI_DIALOG_BUTTON_PAD_HOR 12
#define GUI_TEXT_INPUT_DIALOG_WIDTH 320
#define GUI_TEXT_CELL_WIDTH 20
#define GUI_TEXT_CELL_HEIGHT 26
#define GUI_TEXT_CELL_GAP 2
#define GUI_FOCUS_BORDER_WIDTH 2 /* focus frame of tiles and counter cards */
#define GUI_HOME_COLUMNS 4
#define GUI_HOME_TILE_WIDTH 88
#define GUI_HOME_TILE_HEIGHT 96
#define GUI_HOME_TILE_GAP 12
#define GUI_HOME_TILE_RADIUS 8
#define GUI_HISTORY_HEADER_Y 2 /* range span and totals above the chart */
#define GUI_HISTORY_CHART_Y 20
#define GUI_HISTORY_CHART_WIDTH (GUI_SCREEN_WIDTH - 2 * GUI_PANEL_PADDING)
#define GUI_HISTORY_CHART_HEIGHT 64
#define GUI_HISTORY_LABEL_Y (GUI_HISTORY_CHART_Y + GUI_HISTORY_CHART_HEIGHT + 2) /* x-axis labels */
#define GUI_HISTORY_LABEL_WIDTH 40
#define GUI_HISTORY_SELECTOR_HEIGHT 18 /* range selector row at the bottom */
#define GUI_HISTORY_RANGE_PAD_HOR 8
#define GUI_HISTORY_RANGE_PAD_VER 1

/* Colors (0xRRGGBB, use with lv_color_hex) */
#define GUI_COLOR_CONTENT_BG 0x101827
#define GUI_COLOR_FOCUS 0x00AEEF
#define GUI_COLOR_FIELD_BG 0x3A4250
#define GUI_COLOR_SECONDARY_TEXT 0x9AA4B2 /* labels next to values */
#define GUI_COLOR_CARD_BG 0x282B30 /* tiles and counter cards, like the theme's cards */
