/************************************************************
 * @file    battery_subjects.h
 * @brief   LVGL subjects that mirror the battery service for the GUI
 * @author  dg
 * @date    07 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Integer subjects holding the latest battery values. Boolean values are 0 / 1.
 *        All pointers are valid after gui_battery_subjects_init().
 */
typedef struct {
    lv_subject_t *voltage_mv;
    lv_subject_t *average_current_ma;
    lv_subject_t *state_of_charge_percent;
    lv_subject_t *remaining_capacity_mah;
    lv_subject_t *full_charge_capacity_mah;
    lv_subject_t *time_to_empty_minutes;  /**< Only meaningful if time_to_empty_valid is 1. */
    lv_subject_t *time_to_full_minutes;   /**< Only meaningful if time_to_full_valid is 1. */
    lv_subject_t *time_to_empty_valid;
    lv_subject_t *time_to_full_valid;
    lv_subject_t *is_charging;
} gui_battery_subjects_t;

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Initialize the battery subjects and start the LVGL timer that refreshes them
 *        from the battery service. Must be called from the LVGL task. Safe to call more than once.
 */
void gui_battery_subjects_init(void);

/**
 * @brief Get the battery subjects. gui_battery_subjects_init() must have been called.
 */
gui_battery_subjects_t *gui_battery_subjects(void);

#ifdef __cplusplus
}
#endif
