/************************************************************
 * @file    fake_counter_store.h
 * @brief   In-memory counter store, used when the GUI runs without firmware services
 *          (e.g. in the LVGL live preview)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Get a counter store that keeps everything in RAM. Starts with "Counter 1".."Counter 3"
 *        (ids 0..2, value 0) and supports add, rename and remove like the real store.
 * @return The store; valid for the whole program run.
 */
const gui_counter_store_t *gui_fake_counter_store(void);

#ifdef __cplusplus
}
#endif
