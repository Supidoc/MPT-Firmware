/************************************************************
 * @file    fake_history.h
 * @brief   In-memory counter history with made-up data, used when the GUI runs without firmware
 *          services (e.g. in the LVGL live preview)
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
 * @brief Get a history service that makes up plausible data per counter id. Recorded counts are
 *        added to the current buckets, and clearing a counter empties its history until the
 *        program ends. Nothing rotates as time passes.
 * @return The service; valid for the whole program run.
 */
const gui_history_service_t *gui_fake_history(void);

#ifdef __cplusplus
}
#endif
