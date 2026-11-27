//
// Created by shinobi1733 on 11/27/26.
//

#include "ui.h"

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

/* Callback function when Refresh button is clicked */
static void on_btn_refresh_clicked(GtkButton *btn, gpointer user_data) {
    g_print("[UI] Refreshing parking status...\n");
    /* TODO: Refresh UI counts and grid views */
}

void ui_activate(GtkApplication *app, gpointer user_data) {
    /* Allocate UI context to persist throughout window life */
    ParkingUI *ui = g_new0(ParkingUI, 1);

    ui->builder = gtk_builder_new();
    GError *error = NULL;
    if (!gtk_builder_add_from_file(ui->builder, PARKING_UI_FILE, &error)) {
        g_printerr("Could not load GTK UI file '%s': %s\n",
                   PARKING_UI_FILE, error->message);
        g_clear_error(&error);
        g_object_unref(ui->builder);
        g_free(ui);
        g_application_quit(G_APPLICATION(app));
        return;
    }

    ui->window = GTK_WIDGET(gtk_builder_get_object(ui->builder, "main_window"));
    if (!GTK_IS_APPLICATION_WINDOW(ui->window)) {
        g_printerr("GTK UI file '%s' does not define an application window named 'main_window'.\n",
                   PARKING_UI_FILE);
        g_object_unref(ui->builder);
        g_free(ui);
        g_application_quit(G_APPLICATION(app));
        return;
    }

    gtk_window_set_application(GTK_WINDOW(ui->window), app);

    ui->btn_checkin       = GTK_WIDGET(gtk_builder_get_object(ui->builder, "btn_checkin"));
    ui->btn_checkout      = GTK_WIDGET(gtk_builder_get_object(ui->builder, "btn_checkout"));
    ui->btn_refresh       = GTK_WIDGET(gtk_builder_get_object(ui->builder, "btn_refresh"));
    ui->entry_entry_plate = GTK_WIDGET(gtk_builder_get_object(ui->builder, "entry_entry_plate"));
    ui->entry_exit_plate  = GTK_WIDGET(gtk_builder_get_object(ui->builder, "entry_exit_plate"));

    if (ui->btn_checkin) {
        g_signal_connect(ui->btn_checkin, "clicked", G_CALLBACK(on_btn_checkin_clicked), ui);
    }
    if (ui->btn_refresh) {
        g_signal_connect(ui->btn_refresh, "clicked", G_CALLBACK(on_btn_refresh_clicked), ui);
    }

    gtk_window_present(GTK_WINDOW(ui->window));
}