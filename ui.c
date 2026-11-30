#include "ui.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

/* Helper to get path relative to the executable location */
static char *get_asset_path(const char *filename) {
#ifdef _WIN32
    char exe_path[MAX_PATH];
    GetModuleFileNameA(NULL, exe_path, MAX_PATH);
    char *last_slash = strrchr(exe_path, '\\');
    if (last_slash) {
        *last_slash = '\0';
    }
    return g_build_filename(exe_path, filename, NULL);
#else
    return g_build_filename(".", filename, NULL);
#endif
}

/* Internal structure to hold pointers to widgets needed by callbacks */
typedef struct {
    GtkBuilder *builder;
    GtkWidget  *window;
    GtkWidget  *btn_checkin;
    GtkWidget  *btn_checkout;
    GtkWidget  *btn_refresh;
    GtkWidget  *entry_entry_plate;
    GtkWidget  *entry_exit_plate;
} ParkingUI;

/* Callback function when Check-In button is clicked */
static void on_btn_checkin_clicked(GtkButton *btn, gpointer user_data) {
    ParkingUI *ui = (ParkingUI *)user_data;
    const char *plate = gtk_editable_get_text(GTK_EDITABLE(ui->entry_entry_plate));

    g_print("[UI] Processing entry for vehicle plate: %s\n", plate);
    /* TODO: Call your backend check-in logic here */
}

/* Callback function when Check-Out button is clicked */
static void on_btn_checkout_clicked(GtkButton *btn, gpointer user_data) {
    ParkingUI *ui = (ParkingUI *)user_data;
    const char *plate_or_spot = gtk_editable_get_text(GTK_EDITABLE(ui->entry_exit_plate));

    g_print("[UI] Processing exit for vehicle/spot: %s\n", plate_or_spot);
    /* TODO: Call your backend check-out logic here */
}

/* Callback function when Refresh button is clicked */
static void on_btn_refresh_clicked(GtkButton *btn, gpointer user_data) {
    g_print("[UI] Refreshing parking status...\n");
    /* TODO: Refresh UI counts and grid views */
}

/* Clean up UI context when window is closed */
static void on_window_destroy(GtkWidget *widget, gpointer user_data) {
    ParkingUI *ui = (ParkingUI *)user_data;
    if (ui) {
        if (ui->builder) {
            g_object_unref(ui->builder);
        }
        g_free(ui);
    }
}

void ui_activate(GtkApplication *app, gpointer user_data) {
    /* Allocate UI context */
    ParkingUI *ui = g_new0(ParkingUI, 1);

    /* 1. Resolve path to parking_ui.ui relative to the executable */
    gchar *ui_file_path = get_asset_path("parking_ui.ui");

    ui->builder = gtk_builder_new();
    GError *error = NULL;

    if (!gtk_builder_add_from_file(ui->builder, ui_file_path, &error)) {
        g_printerr("Could not load GTK UI file '%s': %s\n",
                   ui_file_path, error->message);
        g_clear_error(&error);
        g_free(ui_file_path);
        g_object_unref(ui->builder);
        g_free(ui);
        g_application_quit(G_APPLICATION(app));
        return;
    }
    g_free(ui_file_path); /* Free path string after loading */

    /* 2. Retrieve main window */
    ui->window = GTK_WIDGET(gtk_builder_get_object(ui->builder, "main_window"));
    if (!GTK_IS_APPLICATION_WINDOW(ui->window)) {
        g_printerr("GTK UI file 'parking_ui.ui' does not define an application window named 'main_window'.\n");
        g_object_unref(ui->builder);
        g_free(ui);
        g_application_quit(G_APPLICATION(app));
        return;
    }

    gtk_window_set_application(GTK_WINDOW(ui->window), app);

    /* 3. Retrieve widgets */
    ui->btn_checkin       = GTK_WIDGET(gtk_builder_get_object(ui->builder, "btn_checkin"));
    ui->btn_checkout      = GTK_WIDGET(gtk_builder_get_object(ui->builder, "btn_checkout"));
    ui->btn_refresh       = GTK_WIDGET(gtk_builder_get_object(ui->builder, "btn_refresh"));
    ui->entry_entry_plate = GTK_WIDGET(gtk_builder_get_object(ui->builder, "entry_entry_plate"));
    ui->entry_exit_plate  = GTK_WIDGET(gtk_builder_get_object(ui->builder, "entry_exit_plate"));

    /* 4. Connect signals */
    if (ui->btn_checkin) {
        g_signal_connect(ui->btn_checkin, "clicked", G_CALLBACK(on_btn_checkin_clicked), ui);
    }
    if (ui->btn_checkout) {
        g_signal_connect(ui->btn_checkout, "clicked", G_CALLBACK(on_btn_checkout_clicked), ui);
    }
    if (ui->btn_refresh) {
        g_signal_connect(ui->btn_refresh, "clicked", G_CALLBACK(on_btn_refresh_clicked), ui);
    }

    /* 5. Clean up memory on window close */
    g_signal_connect(ui->window, "destroy", G_CALLBACK(on_window_destroy), ui);

    /* 6. Present window */
    gtk_window_present(GTK_WINDOW(ui->window));
}