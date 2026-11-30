//
// Created by shinobi1733 on 11/27/26.
//
#pragma once

#include <gtk/gtk.h>

/**
 * @brief Activates and presents the main GTK4 window loaded from parking_ui-v2.ui.
 * @param app Pointer to the active GtkApplication instance.
 * @param user_data Optional generic pointer (passed from g_signal_connect).
 */
void ui_activate(GtkApplication *app, gpointer user_data);