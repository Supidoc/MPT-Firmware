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
#define GUI_STATUS_BAR_HEIGHT 20
#define GUI_COUNTER_PANEL_WIDTH 400
#define GUI_COUNTER_PANEL_HEIGHT 118 /* fills the area below the status bar */
#define GUI_COUNTER_WIDTH 100
#define GUI_COUNTER_HEIGHT 100 /* title + 32 px value + button row without overlap */
#define GUI_COUNTER_BUTTON_SIZE 20
#define GUI_PANEL_PADDING 8
#define GUI_COUNTER_PANEL_PAD_VER 4
#define GUI_DIALOG_WIDTH 260
#define GUI_DIALOG_BORDER_WIDTH 2
#define GUI_SETTINGS_BUTTON_WIDTH 24
#define GUI_STATUS_BAR_GAP 6 /* between the settings button and the clock */
#define GUI_COUNTERS_VISIBLE 3 /* cards visible at once; more scroll horizontally */
#define GUI_SET_TIME_DIALOG_WIDTH 300
#define GUI_SET_TIME_DIALOG_PAD 4
#define GUI_TIME_FIELD_WIDTH 34
#define GUI_TIME_YEAR_FIELD_WIDTH 56
#define GUI_TIME_FIELD_HEIGHT 30
#define GUI_TIME_FIELD_GAP 2
#define GUI_TIME_DATE_GAP 16 /* extra space between time and date */

/* Colors (0xRRGGBB, use with lv_color_hex) */
#define GUI_COLOR_CONTENT_BG 0x101827
#define GUI_COLOR_FOCUS 0x00AEEF
#define GUI_COLOR_FIELD_BG 0x3A4250
