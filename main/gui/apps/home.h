/************************************************************
 * @file    home.h
 * @brief   Home screen: launcher with one tile per app
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "shell.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief The launcher app (GUI_APP_HOME): a tile (icon and name) for every in_launcher app, in
 *        registration order. Keys: the D-pad moves between the tiles, A opens the focused app;
 *        B and Start do nothing. The tile of the app the user came from is focused.
 */
const gui_app_t *gui_home_app(void);

#ifdef __cplusplus
}
#endif
