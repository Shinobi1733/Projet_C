#include "ui.h"
#include "park.h"
#include "storage.h"
#include "vtype.h"
#include "web.h"

#include <glib/gstdio.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

/* ------------------------------------------------------------------ state */
typedef struct App {
    GtkApplication *app;
    GtkBuilder *builder;
    GtkWidget *window;
    ParkingManager *pm;
    ParkConfig cfg;
    char cfg_path[512];
    char hist_path[512];
    char subscriptions_path[512];
    GPtrArray *cells;                 /* one GtkButton per parking space */
    GPtrArray *recent_profiles;       /* SessionRec* in the same order as dropdown_recent_customer */
    GPtrArray *active_plates;         /* plate strings in the same order as dropdown_active_vehicles */
    GArray *stats_days;               /* time_t values for days represented in history storage */
    time_t selected_stats_day;
    ParkingManager *recent_history_manager;
    unsigned recent_history_count;
    bool updating_stats_days;
    bool updating_recent_customers;
    bool updating_active_vehicles;
    guint timer;
    bool web_ok;
} App;

static void update_web(App *app);

#define W(id) GTK_WIDGET(gtk_builder_get_object(app->builder, (id)))
#define TXT(id) gtk_editable_get_text(GTK_EDITABLE(W(id)))

static void refresh(App *app);

/* --------------------------------------------------------------- helpers */
static char *exe_dir(void) {
#ifdef _WIN32
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    return g_path_get_dirname(path);
#else
    char *link = g_file_read_link("/proc/self/exe", NULL);
    char *dir = link ? g_path_get_dirname(link) : g_strdup(".");
    g_free(link);
    return dir;
#endif
}

/* parking_ui.ui: next to the executable first, then the CMake build dir, then cwd */
static char *find_ui_file(void) {
    char *dir = exe_dir();
    char *p = g_build_filename(dir, "parking_ui.ui", NULL);
    g_free(dir);
    if (g_file_test(p, G_FILE_TEST_EXISTS)) return p;
    g_free(p);
#ifdef PARKING_UI_FILE
    if (g_file_test(PARKING_UI_FILE, G_FILE_TEST_EXISTS)) return g_strdup(PARKING_UI_FILE);
#endif
    return g_strdup("parking_ui.ui");
}

static void say(App *app, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
static void say(App *app, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *s = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    gtk_label_set_text(GTK_LABEL(W("lbl_feedback")), s);
    g_free(s);
}

static void clear_list(GtkWidget *lb) {
    GtkWidget *c;
    while ((c = gtk_widget_get_first_child(lb)) != NULL) gtk_list_box_remove(GTK_LIST_BOX(lb), c);
}

static void add_row(GtkWidget *lb, const char *text) {
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_set_margin_start(l, 8);
    gtk_widget_set_margin_end(l, 8);
    gtk_widget_set_margin_top(l, 4);
    gtk_widget_set_margin_bottom(l, 4);
    gtk_list_box_append(GTK_LIST_BOX(lb), l);
}

static void format_duration(long sec, char *out, size_t n) {
    if (sec < 0) sec = 0;
    snprintf(out, n, "%02ld:%02ld", sec / 3600, (sec % 3600) / 60);
}

static void vehicle_space_id(const App *app, const vehicule *v, char out[SPACE_ID_LEN]) {
    if (v->chosen_space) park_space_id(&app->pm->blocks[v->chosen_space->block_idx], v->chosen_space, out);
    else snprintf(out, SPACE_ID_LEN, "-");
}

static const char *state_name(VehicleState s) {
    switch (s) {
        case STATE_QUEUED: return "waiting in queue";
        case STATE_SEARCHING: return "inside, looking for a place";
        case STATE_WRONG_PLACE: return "on a WRONG place";
        case STATE_SECURITY: return "security sent";
        case STATE_RESERVED: return "reserved (not arrived yet)";
        case STATE_PARKED: return "parked";
        default: return "-";
    }
}

/* ------------------------------------------------------------------- CSS */
static const char *CSS =
    ".cell { min-width: 78px; min-height: 50px; border-radius: 6px; padding: 2px; font-size: 10px; background-image: none; }"
    ".c-free { background-color: #d8f3dc; color: #1b4332; }"
    ".c-vip { background-color: #ffe8a3; color: #5c4500; }"
    ".c-acc { background-color: #cfe8ff; color: #0b3d6b; }"
    ".c-vipacc { background-color: #e5d4ff; color: #3b1f6e; }"
    ".c-busy { background-color: #ffc9c9; color: #7a1212; }"
    ".c-res { background-color: #ffd8a8; color: #7a3e00; }"
    ".c-wrong { background-color: #f3a6d8; color: #6b0f4a; }";
static const char *CELL_CLASSES[] = { "c-free", "c-vip", "c-acc", "c-vipacc", "c-busy", "c-res", "c-wrong", NULL };

static void load_css(void) {
    GtkCssProvider *p = gtk_css_provider_new();
    gtk_css_provider_load_from_string(p, CSS);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(p),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    G_GNUC_END_IGNORE_DEPRECATIONS
    g_object_unref(p);
}

/* ------------------------------------------------------- parking map */
static void update_cell(App *app, GtkWidget *btn) {
    space *sp = g_object_get_data(G_OBJECT(btn), "space");
    char id[SPACE_ID_LEN];
    park_space_id(&app->pm->blocks[sp->block_idx], sp, id);
    bool acc = sp->space_state == USER_ACCESSIBILITY, vip = sp->space_type == USER_VIP;
    const char *tag = vip ? (acc ? "VIP+ACC" : "VIP") : (acc ? "ACC" : "");
    GString *s = g_string_new(id);
    if (tag[0]) g_string_append_printf(s, "  [%s]", tag);

    const char *cls = vip ? (acc ? "c-vipacc" : "c-vip") : (acc ? "c-acc" : "c-free");
    const vehicule *v = sp->voiture;
    if (v) {
        time_t start = v->was_reserved ? v->entry_date : v->clock_in_date;
        char dur[16];
        format_duration((long)(park_now(app->pm) - start), dur, sizeof dur);
        if (v->state == STATE_WRONG_PLACE) {
            long left = park_tolerance_left(app->pm, v);
            g_string_append_printf(s, "\n%s | %s\nWRONG - %ld:%02ld", v->user_id, v->matricule, left < 0 ? 0 : left / 60,
                                   left < 0 ? 0 : left % 60);
            cls = "c-wrong";
        } else {
            g_string_append_printf(s, "\n%s | %s\n%s%s", v->user_id, v->matricule, dur,
                                   v->state == STATE_RESERVED ? " (reserved)" : "");
            cls = v->state == STATE_RESERVED ? "c-res" : "c-busy";
        }
    }
    gtk_button_set_label(GTK_BUTTON(btn), s->str);
    GtkWidget *l = gtk_button_get_child(GTK_BUTTON(btn));
    if (GTK_IS_LABEL(l)) gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    g_string_free(s, TRUE);
    for (int i = 0; CELL_CLASSES[i]; i++) gtk_widget_remove_css_class(btn, CELL_CLASSES[i]);
    gtk_widget_add_css_class(btn, cls);
}

typedef struct { App *app; char plate[PLATE_LEN]; char space_id[SPACE_ID_LEN]; int kind; bool from_queue; } CellCtx;
/* kind: 0 = occupied, 1 = reserved, 2 = free, 3 = vehicle on a wrong place */

static void on_cell_answer(GObject *src, GAsyncResult *res, gpointer data) {
    CellCtx *c = data;
    App *app = c->app;
    GError *err = NULL;
    int idx = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(src), res, &err);
    if (err) { g_error_free(err); g_free(c); return; }

    if (c->kind == 2 && idx == 1) {                              /* assign a vehicle to this free place */
        space *sp = park_find_space(app->pm, c->space_id);
        if (sp == NULL) {
            say(app, "Unknown place.");
        } else if (c->from_queue) {
            vehicule *v = NULL;
            DequeueResult r = park_dequeue_next(app->pm, sp, &v);
            if (r == DQ_OK) say(app, "%s admitted to %s.", v->matricule, c->space_id);
            else if (r == DQ_EMPTY) say(app, "Nobody is waiting in the queues.");
            else say(app, "The next vehicle in the queue is not allowed to use %s.", c->space_id);
        } else {
            say(app, park_guide(app->pm, c->plate, sp) == PL_OK ? "%s guided to %s." : "%s is not allowed to use %s.",
                c->plate, c->space_id);
        }
    } else if (c->kind == 3 && idx == 1) {
        say(app, park_guide(app->pm, c->plate, NULL) == PL_OK ? "%s guided to a valid place." : "No valid place for %s.", c->plate);
    } else if (c->kind == 1 && idx == 1) {
        say(app, park_clock_in(app->pm, c->plate) ? "%s clocked in." : "Could not clock in %s.", c->plate);
    } else if ((c->kind == 0 && idx == 1) || (c->kind == 1 && idx == 2) || (c->kind == 3 && idx == 2)) {
        Bill b;
        if (park_checkout(app->pm, c->plate, &b))
            say(app, "%s left. Total %.3f TND, to pay now %.3f TND (already charged to the card: %.3f).", c->plate, b.amount,
                b.due, b.prepaid);
    }
    refresh(app);
    g_free(c);
}

/* the vehicle an operator can place by clicking a free space: someone already inside, else the queue head */
static void find_inside(vehicule *v, void *user) {
    vehicule **best = user;
    if (*best == NULL && (v->state == STATE_SEARCHING || v->state == STATE_WRONG_PLACE || v->state == STATE_SECURITY)) *best = v;
}

static void on_cell_clicked(GtkButton *btn, gpointer data) {
    App *app = data;
    space *sp = g_object_get_data(G_OBJECT(btn), "space");
    CellCtx *c = g_new0(CellCtx, 1);
    c->app = app;
    park_space_id(&app->pm->blocks[sp->block_idx], sp, c->space_id);
    const vehicule *v = sp->voiture;
    GtkAlertDialog *d;
    if (v) {
        c->kind = v->state == STATE_RESERVED ? 1 : v->state == STATE_WRONG_PLACE ? 3 : 0;
        snprintf(c->plate, sizeof c->plate, "%s", v->matricule);
        Bill est = park_estimate(app->pm, v);
        char since[32] = "-";
        time_t t = v->was_reserved ? v->entry_date : v->clock_in_date;
        const struct tm *tm = localtime(&t);
        if (tm) strftime(since, sizeof since, "%Y-%m-%d %H:%M:%S", tm);
        char *detail = g_strdup_printf(
            "Space: %s (block %c)%s\nVehicle: %s - %s\nUser: %s (%s%s)\nPhone app: %s | Payment: %s\n"
            "State: %s\nSince: %s\nTotal so far: %.3f TND (card already charged: %.3f, security fees: %.3f)",
            c->space_id, v->chosen_block_letter, sp->borrowed ? " - visitor space lent to a VIP" : "",
            v->matricule, vtype_name(v->vehicule_type), v->user_id,
            v->user_type == USER_VIP ? "VIP" : "visitor",
            v->user_state == USER_ACCESSIBILITY ? ", accessibility" : "", v->has_phone ? "yes" : "no",
            v->pay == PAY_CARD ? v->card_id : "cash", state_name(v->state), since, est.amount, est.prepaid, est.fines);
        d = gtk_alert_dialog_new("Space %s", c->space_id);
        gtk_alert_dialog_set_detail(d, detail);
        g_free(detail);
        const char *b0[] = { "Close", "Check out", NULL };
        const char *b1[] = { "Close", "Clock in", "Cancel & bill", NULL };
        const char *b3[] = { "Close", "Guide to a valid place", "Send out & bill", NULL };
        gtk_alert_dialog_set_buttons(d, c->kind == 1 ? b1 : c->kind == 3 ? b3 : b0);
    } else {
        c->kind = 2;
        vehicule *cand = NULL;
        park_foreach_vehicle(app->pm, find_inside, &cand);
        c->from_queue = cand == NULL;
        if (cand == NULL) cand = queue_front(!queue_is_empty(app->pm->vip_queue) ? app->pm->vip_queue : app->pm->visitor_queue);
        else snprintf(c->plate, sizeof c->plate, "%s", cand->matricule);
        d = gtk_alert_dialog_new("Free space %s", c->space_id);
        if (cand) {
            char *detail = g_strdup_printf("Place %s (%s) on this space?", cand->matricule, c->from_queue ? "next in the queue" : state_name(cand->state));
            gtk_alert_dialog_set_detail(d, detail);
            g_free(detail);
            const char *b[] = { "Cancel", "Assign here", NULL };
            gtk_alert_dialog_set_buttons(d, b);
        } else {
            gtk_alert_dialog_set_detail(d, "Nobody is waiting.");
            const char *b[] = { "Close", NULL };
            gtk_alert_dialog_set_buttons(d, b);
        }
    }
    gtk_alert_dialog_set_cancel_button(d, 0);
    gtk_alert_dialog_choose(d, GTK_WINDOW(app->window), NULL, on_cell_answer, c);
    g_object_unref(d);
}

static void rebuild_grids(App *app) {
    GtkNotebook *nb = GTK_NOTEBOOK(W("blocks_notebook"));
    while (gtk_notebook_get_n_pages(nb) > 0) gtk_notebook_remove_page(nb, 0);
    g_ptr_array_set_size(app->cells, 0);
    for (int b = 0; b < app->pm->num_blocks; b++) {
        block *blk = &app->pm->blocks[b];
        GtkWidget *grid = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
        gtk_grid_set_column_spacing(GTK_GRID(grid), 4);
        gtk_widget_set_margin_top(grid, 10);
        gtk_widget_set_margin_start(grid, 10);
        gtk_widget_set_hexpand(grid, TRUE);
        gtk_widget_set_vexpand(grid, TRUE);
        gtk_widget_set_halign(grid, GTK_ALIGN_FILL);
        gtk_widget_set_valign(grid, GTK_ALIGN_FILL);
        gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
        gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE);
        for (int r = 0; r < blk->block_lines; r++)
            for (int c = 0; c < blk->block_cols; c++) {
                GtkWidget *btn = gtk_button_new_with_label("");
                gtk_widget_add_css_class(btn, "cell");
                gtk_widget_set_hexpand(btn, TRUE);
                gtk_widget_set_vexpand(btn, TRUE);
                g_object_set_data(G_OBJECT(btn), "space", &blk->espace[r][c]);
                g_signal_connect(btn, "clicked", G_CALLBACK(on_cell_clicked), app);
                gtk_grid_attach(GTK_GRID(grid), btn, c, r, 1, 1);
                g_ptr_array_add(app->cells, btn);
            }
        GtkWidget *sw = gtk_scrolled_window_new();
        gtk_widget_set_hexpand(sw, TRUE);
        gtk_widget_set_vexpand(sw, TRUE);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), grid);
        char *title = g_strdup_printf("Block %c (%dx%d)", blk->block_letter, blk->block_lines, blk->block_cols);
        gtk_notebook_append_page(nb, sw, gtk_label_new(title));
        g_free(title);
    }
}

/* ------------------------------------------------------ queues / lists */
typedef struct { App *app; GtkWidget *lb; int n; } ListCtx;

static void queue_row(void *data, void *user) {
    const vehicule *v = data;
    ListCtx *c = user;
    char *s = g_strdup_printf("#%d  %s  -  %s  -  %s%s%s", ++c->n, v->matricule, v->user_id,
                              vtype_name(v->vehicule_type), v->user_state == USER_ACCESSIBILITY ? "  [ACC]" : "",
                              v->accepts_terms ? "  [T&C]" : "");
    add_row(c->lb, s);
    g_free(s);
}

static void refresh_recent_customers(App *app) {
    GtkStringList *model = gtk_string_list_new(NULL);
    gtk_string_list_append(model, "Select a recent customer...");
    g_ptr_array_set_size(app->recent_profiles, 0);

    GHashTable *seen = g_hash_table_new(g_str_hash, g_str_equal);
    unsigned history_count = list_size(app->pm->history);
    for (unsigned i = history_count; i > 0 && app->recent_profiles->len < 10; i--) {
        SessionRec *rec = list_get(app->pm->history, i - 1);
        if (!rec || !rec->user_id[0] || !rec->matricule[0] ||
            g_hash_table_contains(seen, rec->user_id)) continue;
        g_hash_table_add(seen, rec->user_id);
        char *label = g_strdup_printf("%s  |  %s", rec->user_id, rec->matricule);
        gtk_string_list_append(model, label);
        g_free(label);
        g_ptr_array_add(app->recent_profiles, rec);
    }
    g_hash_table_unref(seen);

    app->updating_recent_customers = true;
    gtk_drop_down_set_model(GTK_DROP_DOWN(W("dropdown_recent_customer")), G_LIST_MODEL(model));
    gtk_drop_down_set_selected(GTK_DROP_DOWN(W("dropdown_recent_customer")), 0);
    app->updating_recent_customers = false;
    g_object_unref(model);
    app->recent_history_manager = app->pm;
    app->recent_history_count = history_count;
}

static void on_recent_customer_changed(GObject *object, GParamSpec *spec, gpointer data) {
    (void)object;
    (void)spec;
    App *app = data;
    if (app->updating_recent_customers) return;
    guint selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(W("dropdown_recent_customer")));
    if (selected == 0 || selected == GTK_INVALID_LIST_POSITION ||
        selected - 1 >= app->recent_profiles->len) return;

    const SessionRec *rec = g_ptr_array_index(app->recent_profiles, selected - 1);
    gtk_editable_set_text(GTK_EDITABLE(W("entry_user_id")), rec->user_id);
    gtk_editable_set_text(GTK_EDITABLE(W("entry_entry_plate")), rec->matricule);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(W("dropdown_utype")),
                               park_vip_is_active(app->pm, rec->user_id) ? 1 : 0);
    if (rec->vehicule_type >= VTYPE_ACTIVE_START &&
        rec->vehicule_type < VTYPE_ACTIVE_START + VTYPE_ACTIVE_COUNT)
        gtk_drop_down_set_selected(GTK_DROP_DOWN(W("dropdown_vtype")),
                                   (guint)(rec->vehicule_type - VTYPE_ACTIVE_START));
}

typedef struct {
    App *app;
    GtkStringList *model;
    const char *selected_plate;
    guint selected_index;
} ActiveVehicleCtx;

static void active_vehicle_row(vehicule *v, void *user) {
    ActiveVehicleCtx *ctx = user;
    char detail[64] = "";
    int queue_position = park_queue_position(ctx->app->pm, v);
    if (queue_position > 0) {
        snprintf(detail, sizeof detail, " | queue #%d", queue_position);
    } else if (v->chosen_space) {
        char space_id[SPACE_ID_LEN];
        vehicle_space_id(ctx->app, v, space_id);
        snprintf(detail, sizeof detail, " | space %s", space_id);
    }
    char *label = g_strdup_printf("%s  |  %s  |  %s%s", v->matricule, v->user_id,
                                  state_name(v->state), detail);
    gtk_string_list_append(ctx->model, label);
    g_free(label);
    g_ptr_array_add(ctx->app->active_plates, g_strdup(v->matricule));
    if (ctx->selected_plate && !strcmp(v->matricule, ctx->selected_plate))
        ctx->selected_index = ctx->app->active_plates->len;
}

static void refresh_active_vehicles(App *app) {
    char selected_plate[PLATE_LEN];
    snprintf(selected_plate, sizeof selected_plate, "%s", TXT("entry_exit_plate"));
    GtkStringList *model = gtk_string_list_new(NULL);
    gtk_string_list_append(model, "Select a car already in the system...");
    g_ptr_array_set_size(app->active_plates, 0);
    ActiveVehicleCtx ctx = { app, model, selected_plate, 0 };
    park_foreach_vehicle(app->pm, active_vehicle_row, &ctx);

    app->updating_active_vehicles = true;
    gtk_drop_down_set_model(GTK_DROP_DOWN(W("dropdown_active_vehicles")), G_LIST_MODEL(model));
    gtk_drop_down_set_selected(GTK_DROP_DOWN(W("dropdown_active_vehicles")), ctx.selected_index);
    app->updating_active_vehicles = false;
    g_object_unref(model);
}

static void on_active_vehicle_changed(GObject *object, GParamSpec *spec, gpointer data) {
    (void)object;
    (void)spec;
    App *app = data;
    if (app->updating_active_vehicles) return;
    guint selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(W("dropdown_active_vehicles")));
    if (selected == 0 || selected == GTK_INVALID_LIST_POSITION ||
        selected - 1 >= app->active_plates->len) return;
    gtk_editable_set_text(GTK_EDITABLE(W("entry_exit_plate")),
                          g_ptr_array_index(app->active_plates, selected - 1));
}

static void reservation_row(void *data, void *user) {
    const vehicule *v = data;
    ListCtx *c = user;
    char id[SPACE_ID_LEN];
    vehicle_space_id(c->app, v, id);
    long left = (long)(v->entry_date + (time_t)c->app->pm->reserve_timeout_min * 60 - park_now(c->app->pm));
    char *s = g_strdup_printf("%s  -  space %s  -  expires in %ld:%02ld", v->matricule, id, left / 60 < 0 ? 0 : left / 60,
                              left < 0 ? 0 : left % 60);
    add_row(c->lb, s);
    g_free(s);
}

static void inside_row(vehicule *v, void *user) {
    ListCtx *c = user;
    if (v->state != STATE_SEARCHING && v->state != STATE_WRONG_PLACE && v->state != STATE_SECURITY) return;
    char *s;
    if (v->state == STATE_SECURITY) {
        s = g_strdup_printf("%s  -  SECURITY sent  -  fee %.3f TND  -  guide or send out", v->matricule, v->fines);
    } else {
        long left = park_tolerance_left(c->app->pm, v);
        s = g_strdup_printf("%s  -  %s  -  wrong places %d/3  -  security in %ld:%02ld", v->matricule,
                            v->state == STATE_WRONG_PLACE ? "on a WRONG place" : "choosing a place", v->wrong_attempts,
                            left < 0 ? 0 : left / 60, left < 0 ? 0 : left % 60);
    }
    add_row(c->lb, s);
    g_free(s);
}

static void journal_row(const JournalEntry *e, void *user) {
    char ts[16] = "--:--:--", *s;
    const struct tm *tm = localtime(&e->t);
    if (tm) strftime(ts, sizeof ts, "%H:%M:%S", tm);
    s = g_strdup_printf("[%s]  %s", ts, e->msg);
    add_row(user, s);
    g_free(s);
}

static void refresh_daily_stats(App *app) {
    time_t *dates = NULL;
    size_t count = 0;
    GtkDropDown *dropdown = GTK_DROP_DOWN(W("dropdown_stats_date"));
    GtkWidget *stats_label = W("lbl_stats");
    if (!park_history_dates(app->pm, &dates, &count)) {
        gtk_widget_set_sensitive(GTK_WIDGET(dropdown), FALSE);
        gtk_label_set_text(GTK_LABEL(W("lbl_revenue")), "—");
        gtk_label_set_text(GTK_LABEL(stats_label), "Could not read the recorded dates from parking history.");
        return;
    }

    bool dates_changed = count != app->stats_days->len;
    for (size_t i = 0; !dates_changed && i < count; i++)
        dates_changed = dates[i] != g_array_index(app->stats_days, time_t, (guint)i);

    if (dates_changed) {
        guint selected = GTK_INVALID_LIST_POSITION;
        GtkStringList *model = gtk_string_list_new(NULL);
        g_array_set_size(app->stats_days, 0);
        for (size_t i = 0; i < count; i++) {
            char date_text[32];
            const struct tm *date = localtime(&dates[i]);
            if (date && strftime(date_text, sizeof date_text, "%Y-%m-%d", date))
                gtk_string_list_append(model, date_text);
            g_array_append_val(app->stats_days, dates[i]);
            if (dates[i] == app->selected_stats_day) selected = (guint)i;
        }
        if (count && selected == GTK_INVALID_LIST_POSITION) selected = 0;
        app->updating_stats_days = true;
        gtk_drop_down_set_model(dropdown, G_LIST_MODEL(model));
        gtk_drop_down_set_selected(dropdown, selected);
        app->updating_stats_days = false;
        app->selected_stats_day = selected < count ? dates[selected] : 0;
        g_object_unref(model);
    }
    free(dates);

    gtk_widget_set_sensitive(GTK_WIDGET(dropdown), count > 0);
    if (!count) {
        gtk_label_set_text(GTK_LABEL(W("lbl_revenue")), "0.000 TND");
        gtk_frame_set_label(GTK_FRAME(W("frame_stats_revenue")), "Revenue for selected date");
        gtk_label_set_text(GTK_LABEL(stats_label),
                           "No completed stays are registered in storage yet. Dates appear here when a stay is recorded.");
        return;
    }

    ParkDailyStats stats;
    if (!park_stats_for_day(app->pm, app->selected_stats_day, &stats)) {
        gtk_label_set_text(GTK_LABEL(stats_label), "Could not calculate statistics for the selected date.");
        return;
    }

    char date_text[32] = "Unknown date";
    struct tm *date = localtime(&app->selected_stats_day);
    if (date) strftime(date_text, sizeof date_text, "%Y-%m-%d", date);
    double total_revenue = stats.parking_revenue;
    if (stats.vip_subscription_revenue_available) total_revenue += stats.vip_subscription_revenue;
    char *frame_label = g_strdup_printf("Revenue attributed to %s", date_text);
    gtk_frame_set_label(GTK_FRAME(W("frame_stats_revenue")), frame_label);
    g_free(frame_label);
    char *revenue = g_strdup_printf("%.3f TND", total_revenue);
    gtk_label_set_text(GTK_LABEL(W("lbl_revenue")), revenue);
    g_free(revenue);

    GString *text = g_string_new(NULL);
    g_string_append_printf(text, "Completed stays: %d (%d with a security fee)\n",
                           stats.completed_stays, stats.fined_stays);
    g_string_append_printf(text, "Completed-stay revenue: %.3f TND (attributed by completion date)\n",
                           stats.parking_revenue);
    g_string_append_printf(text, "Average stay: %.1f minutes\n", stats.avg_stay_min);
    if (stats.vip_subscription_revenue_available) {
        g_string_append_printf(text, "VIP subscriptions: %d active | daily accrual %.3f TND\n",
                               stats.vip_subscribers, stats.vip_subscription_revenue);
    } else {
        g_string_append(text, "VIP subscription accrual for past dates is not recorded in the existing storage.\n");
    }
    g_string_append(text, "\nStays by vehicle type:\n");
    static const struct { const char *path; int first; } type_groups[] = {
        { "2-wheeled > cycles > electric", 0 },
        { "2-wheeled > cycles > manual", 2 },
        { "2-wheeled > motocycles > electric", 4 },
        { "2-wheeled > motocycles > normal (fuel)", 6 },
        { "4-wheeled > light_cars > fuel_cars", 8 },
        { "4-wheeled > light_cars > e_cars > hybrid", 10 },
        { "4-wheeled > light_cars > e_cars > pure electric", 12 },
        { "4-wheeled > heavy_cars > e_heavy > hybrid", 14 },
        { "4-wheeled > heavy_cars > e_heavy > pure electric", 16 },
        { "4-wheeled > heavy_cars > fuel_heavy", 18 }
    };
    for (size_t group = 0; group < G_N_ELEMENTS(type_groups); group++) {
        int first = type_groups[group].first;
        g_string_append_printf(text, "   %s: %s %d | %s %d\n", type_groups[group].path,
                               vtype_name(first), stats.by_type[first],
                               vtype_name(first + 1), stats.by_type[first + 1]);
    }
    bool has_legacy = false;
    for (int i = VTYPE_LEGACY_START; i < VTYPE_TOTAL; i++) has_legacy |= stats.by_type[i] > 0;
    if (has_legacy) {
        g_string_append(text, "   Legacy history types:\n");
        for (int i = VTYPE_LEGACY_START; i < VTYPE_TOTAL; i++)
            if (stats.by_type[i] > 0)
                g_string_append_printf(text, "      %-28s %d\n", vtype_name(i), stats.by_type[i]);
    }
    gtk_label_set_text(GTK_LABEL(stats_label), text->str);
    g_string_free(text, TRUE);
}

static void on_stats_day_changed(GObject *object, GParamSpec *spec, gpointer data) {
    (void)object;
    (void)spec;
    App *app = data;
    if (app->updating_stats_days) return;
    guint selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(W("dropdown_stats_date")));
    if (selected >= app->stats_days->len) return;
    app->selected_stats_day = g_array_index(app->stats_days, time_t, selected);
    refresh_daily_stats(app);
}

static void refresh(App *app) {
    ParkingManager *pm = app->pm;
    ParkStats st;
    park_stats(pm, &st);
    char *s;

    s = g_strdup_printf("%d", st.total);          gtk_label_set_text(GTK_LABEL(W("lbl_total_spots")), s);    g_free(s);
    s = g_strdup_printf("%d", st.free_total);     gtk_label_set_text(GTK_LABEL(W("lbl_avail_spots")), s);    g_free(s);
    s = g_strdup_printf("%d", st.occupied);       gtk_label_set_text(GTK_LABEL(W("lbl_occupied_spots")), s); g_free(s);
    s = g_strdup_printf("%d", st.vip_queue + st.visitor_queue);
    gtk_label_set_text(GTK_LABEL(W("lbl_queue_count")), s);
    g_free(s);

    GtkWidget *alert = W("lbl_alert");
    gtk_widget_set_visible(alert, pm->access_alert);
    if (pm->access_alert)
        gtk_label_set_text(GTK_LABEL(alert), "ALERT: fewer than 2 accessibility spaces are configured. "
                                             "Call 199 to inform the administration of this non-compliance.");

    for (guint i = 0; i < app->cells->len; i++) update_cell(app, g_ptr_array_index(app->cells, i));

    if (app->recent_history_manager != pm || app->recent_history_count != list_size(pm->history))
        refresh_recent_customers(app);
    refresh_active_vehicles(app);

    ListCtx ctx = { app, W("list_vip_queue"), 0 };
    clear_list(ctx.lb);
    queue_foreach(pm->vip_queue, queue_row, &ctx);
    ctx.lb = W("list_visitor_queue"); ctx.n = 0;
    clear_list(ctx.lb);
    queue_foreach(pm->visitor_queue, queue_row, &ctx);
    ctx.lb = W("list_inside"); ctx.n = 0;
    clear_list(ctx.lb);
    park_foreach_vehicle(pm, inside_row, &ctx);
    ctx.lb = W("list_reservations"); ctx.n = 0;
    clear_list(ctx.lb);
    list_foreach(pm->reservations, reservation_row, &ctx);

    GtkWidget *jl = W("list_journal");
    clear_list(jl);
    park_journal_foreach(pm, 150, journal_row, jl);

    refresh_daily_stats(app);
}

/* ------------------------------------------------------------ actions */
static bool read_info(App *app, VehicleInfo *i) {
    memset(i, 0, sizeof *i);
    snprintf(i->user_id, sizeof i->user_id, "%s", TXT("entry_user_id"));
    snprintf(i->matricule, sizeof i->matricule, "%s", TXT("entry_entry_plate"));
    guint vt = gtk_drop_down_get_selected(GTK_DROP_DOWN(W("dropdown_vtype")));
    i->vehicule_type = vt < VTYPE_ACTIVE_COUNT ? (int)vt + VTYPE_ACTIVE_START : -1;
    bool vip_selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(W("dropdown_utype"))) == 1;
    if (vip_selected && !park_vip_is_active(app->pm, i->user_id)) {
        say(app, "This user has no active VIP subscription. Subscribe using the customer web app first.");
        return false;
    }
    i->user_type = vip_selected ? USER_VIP : USER_NORMAL;
    i->user_state = gtk_check_button_get_active(GTK_CHECK_BUTTON(W("chk_access"))) ? USER_ACCESSIBILITY : USER_STANDARD;
    i->has_phone = gtk_check_button_get_active(GTK_CHECK_BUTTON(W("chk_phone")));
    i->accepts_terms = gtk_check_button_get_active(GTK_CHECK_BUTTON(W("chk_terms")));
    i->pay = gtk_drop_down_get_selected(GTK_DROP_DOWN(W("dropdown_pay"))) == 1 ? PAY_CARD : PAY_CASH;
    snprintf(i->card_id, sizeof i->card_id, "%s", TXT("entry_card"));
    if (!i->user_id[0] || !i->matricule[0]) { say(app, "Enter the user id and the vehicle plate."); return false; }
    if (i->pay == PAY_CARD && !i->card_id[0]) { say(app, "Enter the credit card id or choose cash."); return false; }
    return true;
}

static void on_checkin(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    VehicleInfo info;
    if (!read_info(app, &info)) return;
    vehicule *v;
    switch (park_check_in(app->pm, &info, &v)) {
        case ENQ_OK:
            say(app, "%s signed in and joined the %s queue.%s", v->matricule, v->user_type == USER_VIP ? "VIP" : "visitor",
                v->downgraded ? " (a VIP needs the phone app: treated as a visitor)" : "");
            gtk_editable_set_text(GTK_EDITABLE(W("entry_entry_plate")), "");
            break;
        case ENQ_FULL: say(app, "The queue is full: please wait outside or leave."); break;
        case ENQ_DUPLICATE: say(app, "This vehicle is already in the parking system."); break;
        case ENQ_UNSERVICEABLE: say(app, "Sorry: this parking has no place that could ever serve this customer (discarded)."); break;
        case ENQ_INVALID: say(app, "Invalid data (plate, user id or vehicle type)."); break;
        default: say(app, "Out of memory."); break;
    }
    refresh(app);
}

static void on_reserve(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    VehicleInfo info;
    if (!read_info(app, &info)) return;
    vehicule *v;
    switch (park_reserve(app->pm, &info, NULL, &v)) {
        case RES_OK: {
            char id[SPACE_ID_LEN];
            vehicle_space_id(app, v, id);
            say(app, "Space %s reserved for %s (billing started, expires in %d min).", id, v->matricule,
                app->pm->reserve_timeout_min);
            break;
        }
        case RES_NOT_VIP: say(app, "Only VIP customers with the phone app can reserve."); break;
        case RES_DUPLICATE: say(app, "This vehicle is already in the parking system."); break;
        case RES_NO_SPACE: say(app, "No free space available for this customer right now."); break;
        default: say(app, "Out of memory."); break;
    }
    refresh(app);
}

static void on_clockin(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    const char *plate = TXT("entry_exit_plate");
    say(app, park_clock_in(app->pm, plate) ? "%s clocked in." : "No reservation found for %s.", plate);
    refresh(app);
}

static void on_checkout(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    char plate[PLATE_LEN];
    snprintf(plate, sizeof plate, "%s", TXT("entry_exit_plate"));
    Bill bill;
    if (!park_checkout(app->pm, plate, &bill)) say(app, "Vehicle \"%s\" not found.", plate);
    else say(app, "%s left. Stay %ld min. Total %.3f TND = offset %.3f + usage %.3f + security fees %.3f.\n"
                  "Already charged to the card: %.3f TND. TO PAY NOW: %.3f TND.", plate, bill.seconds / 60, bill.amount,
             bill.offset, bill.usage, bill.fines, bill.prepaid, bill.due);
    gtk_editable_set_text(GTK_EDITABLE(W("entry_exit_plate")), "");
    refresh(app);
}

static void on_guide(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    const char *plate = TXT("entry_exit_plate");
    PlaceResult r = park_guide(app->pm, plate, NULL);
    say(app, r == PL_OK ? "%s guided to a valid place." : r == PL_NONE ? "No free place can serve %s." :
             "%s is not looking for a place.", plate);
    refresh(app);
}

static void on_exit_plate_changed(GtkEditable *e, gpointer data) {
    (void)e;
    App *app = data;
    vehicule *v = park_find(app->pm, TXT("entry_exit_plate"));
    GtkWidget *l = W("lbl_exit_summary");
    if (!v) { gtk_label_set_text(GTK_LABEL(l), "Duration: - | Total: 0.000 TND"); return; }
    Bill b = park_estimate(app->pm, v);
    char id[SPACE_ID_LEN], dur[16];
    vehicle_space_id(app, v, id);
    format_duration(b.seconds, dur, sizeof dur);
    char *s = g_strdup_printf("%s | space %s | duration %s | total %.3f TND | to pay %.3f TND", state_name(v->state), id, dur,
                              b.amount, b.due);
    gtk_label_set_text(GTK_LABEL(l), s);
    g_free(s);
}

static void on_pop_queue(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    vehicule *v = NULL;
    char id[SPACE_ID_LEN];
    switch (park_dequeue_next(app->pm, NULL, &v)) {
        case DQ_OK: vehicle_space_id(app, v, id); say(app, "%s admitted to %s.", v->matricule, id); break;
        case DQ_OK_BYPASS: vehicle_space_id(app, v, id);
            say(app, "Main lane blocked: %s went through the middle lane to %s.", v->matricule, id); break;
        case DQ_EMPTY: say(app, "Nobody is waiting."); break;
        default: say(app, "The vehicle at the head of the queue cannot be placed (no matching free space)."); break;
    }
    refresh(app);
}

static void on_time(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    park_advance_time(app->pm, 3600);
    park_tick(app->pm);
    say(app, "Demo clock advanced by 1 hour.");
    refresh(app);
}

static gboolean on_tick(gpointer data) {
    App *app = data;
    park_tick(app->pm);
    if (gtk_switch_get_active(GTK_SWITCH(W("switch_auto")))) {
        DequeueResult r;
        do { r = park_dequeue_next(app->pm, NULL, NULL); } while (r == DQ_OK || r == DQ_OK_BYPASS);
    }
    refresh(app);
    return G_SOURCE_CONTINUE;
}

static void on_refresh(GtkButton *b, gpointer data) { (void)b; refresh(data); }

/* ----------------------------------------------------------- settings */
static void set_num(App *app, const char *id, const char *fmt, double v) {
    char buf[32];
    snprintf(buf, sizeof buf, fmt, v);
    gtk_editable_set_text(GTK_EDITABLE(W(id)), buf);
}

static void cfg_to_widgets(App *app) {
    char blocks[128];
    park_blocks_to_string(&app->cfg, blocks, sizeof blocks);
    gtk_editable_set_text(GTK_EDITABLE(W("cfg_blocks")), blocks);
    set_num(app, "cfg_vip_std", "%.0f", app->cfg.n_vip_std);
    set_num(app, "cfg_vip_acc", "%.0f", app->cfg.n_vip_acc);
    set_num(app, "cfg_vis_acc", "%.0f", app->cfg.n_vis_acc);
    gtk_editable_set_text(GTK_EDITABLE(W("cfg_vip_ids")), app->cfg.vip_ids);
    gtk_editable_set_text(GTK_EDITABLE(W("cfg_accvip_ids")), app->cfg.acc_vip_ids);
    gtk_editable_set_text(GTK_EDITABLE(W("cfg_accvis_ids")), app->cfg.acc_vis_ids);
    set_num(app, "cfg_offset", "%.3f", app->cfg.offset);
    set_num(app, "cfg_hour", "%.3f", app->cfg.hour_price);
    set_num(app, "cfg_vip_fee", "%.3f", app->cfg.vip_monthly_fee);
    set_num(app, "cfg_vipq", "%.0f", app->cfg.vip_queue_cap);
    set_num(app, "cfg_visq", "%.0f", app->cfg.visitor_queue_cap);
    set_num(app, "cfg_lanes", "%.0f", app->cfg.lanes);
    set_num(app, "cfg_timeout", "%.0f", app->cfg.reserve_timeout_min);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(W("chk_web_lan")), app->cfg.web_lan);
    set_num(app, "cfg_secfee", "%.3f", app->cfg.security_fee);
    set_num(app, "cfg_tolerance", "%.0f", app->cfg.wrong_tolerance_min);
}

static void cfg_msg(App *app, const char *m) { gtk_label_set_text(GTK_LABEL(W("lbl_cfg_msg")), m); }

static void read_pricing(App *app, ParkConfig *c) {
    c->offset = atof(TXT("cfg_offset"));
    c->hour_price = atof(TXT("cfg_hour"));
    c->vip_monthly_fee = atof(TXT("cfg_vip_fee"));
    c->vip_queue_cap = atoi(TXT("cfg_vipq"));
    c->visitor_queue_cap = atoi(TXT("cfg_visq"));
    c->lanes = atoi(TXT("cfg_lanes"));
    c->reserve_timeout_min = atoi(TXT("cfg_timeout"));
    c->web_lan = gtk_check_button_get_active(GTK_CHECK_BUTTON(W("chk_web_lan")));
    c->security_fee = atof(TXT("cfg_secfee"));
    c->wrong_tolerance_min = atoi(TXT("cfg_tolerance"));
}

static void on_apply_pricing(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    ParkConfig c = app->cfg;
    read_pricing(app, &c);
    char msg[160];
    if (park_config_validate(&c, msg, sizeof msg) == CFG_ERR) { cfg_msg(app, msg); return; }
    bool lan_changed = c.web_lan != app->cfg.web_lan;
    app->cfg = c;
    park_apply_pricing(app->pm, &c);
    if (lan_changed) { web_stop(); update_web(app); }
    cfg_msg(app, storage_save_config(app->cfg_path, &c) ? "Pricing and rules saved." : "Applied, but the config file could not be written.");
    refresh(app);
}

static void on_apply_layout(GtkButton *b, gpointer data) {
    (void)b;
    App *app = data;
    if (park_vehicles_inside(app->pm) > 0) {
        char *m = g_strdup_printf("The parking must be empty to change its layout (%d vehicle(s) inside).", park_vehicles_inside(app->pm));
        cfg_msg(app, m);
        g_free(m);
        return;
    }
    ParkConfig c = app->cfg;
    read_pricing(app, &c);
    c.num_blocks = park_parse_blocks(TXT("cfg_blocks"), c.blocks, MAX_BLOCKS);
    if (c.num_blocks < 0) { c.num_blocks = 0; cfg_msg(app, "Blocks must look like A:4x6,B:3x5 (unique letters, sizes 1-30)."); return; }
    c.n_vip_std = atoi(TXT("cfg_vip_std"));
    c.n_vip_acc = atoi(TXT("cfg_vip_acc"));
    c.n_vis_acc = atoi(TXT("cfg_vis_acc"));
    snprintf(c.vip_ids, IDS_LEN, "%s", TXT("cfg_vip_ids"));
    snprintf(c.acc_vip_ids, IDS_LEN, "%s", TXT("cfg_accvip_ids"));
    snprintf(c.acc_vis_ids, IDS_LEN, "%s", TXT("cfg_accvis_ids"));

    char msg[160];
    CfgStatus status = park_config_validate(&c, msg, sizeof msg);
    if (status == CFG_ERR) { cfg_msg(app, msg); return; }
    ParkingManager *n = park_new(&c);
    if (!n) { cfg_msg(app, "Could not build the parking."); return; }
    n->time_shift = app->pm->time_shift;
    park_set_history_file(n, app->hist_path);
    park_set_subscriptions_file(n, app->subscriptions_path);
    storage_load_history(app->hist_path, n);
    if (storage_load_subscriptions(app->subscriptions_path, n) < 0)
        cfg_msg(app, "Could not load VIP subscription data.");
    park_free(app->pm);
    app->pm = n;
    app->cfg = c;
    rebuild_grids(app);
    storage_save_config(app->cfg_path, &c);
    char *m = g_strdup_printf("Layout applied: %d spaces.%s%s", park_total_spaces(n), status == CFG_WARN_ACCESS ? " " : "",
                              status == CFG_WARN_ACCESS ? msg : "");
    cfg_msg(app, m);
    g_free(m);
    refresh(app);
}

/* ---------------------------------------------------------- life cycle */
static ParkingManager *web_get_pm(void *user);

static void update_web(App *app) {
    GError *err = NULL;
    app->web_ok = web_start(WEB_DEFAULT_PORT, app->cfg.web_lan, web_get_pm, app, &err);
    char *txt;
    if (!app->web_ok) {
        txt = g_strdup_printf("Customer web app NOT started: %s", err ? err->message : "unknown error");
    } else if (app->cfg.web_lan) {
        char *ip = web_lan_address();
        txt = ip ? g_strdup_printf("Customer web app - on THIS computer: http://localhost:%d   |   on a PHONE (same network): http://%s:%d",
                                   WEB_DEFAULT_PORT, ip, WEB_DEFAULT_PORT)
                 : g_strdup_printf("Customer web app: http://localhost:%d (no network address found - are you connected?)", WEB_DEFAULT_PORT);
        g_free(ip);
    } else {
        txt = g_strdup_printf("Customer web app (this computer only): http://localhost:%d  -  enable phones in Settings", WEB_DEFAULT_PORT);
    }
    gtk_label_set_text(GTK_LABEL(W("lbl_web")), txt);
    g_free(txt);
    g_clear_error(&err);
}

static ParkingManager *web_get_pm(void *user) { return ((App *)user)->pm; }

static void on_window_destroy(GtkWidget *w, gpointer data) {
    (void)w;
    App *app = data;
    if (app->timer) g_source_remove(app->timer);
    web_stop();
    park_free(app->pm);
    g_ptr_array_free(app->cells, TRUE);
    g_ptr_array_free(app->recent_profiles, TRUE);
    g_ptr_array_free(app->active_plates, TRUE);
    g_array_unref(app->stats_days);
    g_object_unref(app->builder);
    g_free(app);
}

#define CONNECT(id, sig, cb) g_signal_connect(W(id), sig, G_CALLBACK(cb), app)

void ui_activate(GtkApplication *gapp, gpointer user_data) {
    (void)user_data;
    App *app = g_new0(App, 1);
    app->app = gapp;
    app->cells = g_ptr_array_new();
    app->recent_profiles = g_ptr_array_new();
    app->active_plates = g_ptr_array_new_with_free_func(g_free);

    /* 1. UI definition */
    char *ui_path = find_ui_file();
    GError *err = NULL;
    app->builder = gtk_builder_new();
    if (!gtk_builder_add_from_file(app->builder, ui_path, &err)) {
        g_printerr("Could not load '%s': %s\n", ui_path, err->message);
        g_clear_error(&err);
        g_free(ui_path);
        g_object_unref(app->builder);
        g_ptr_array_free(app->cells, TRUE);
        g_ptr_array_free(app->recent_profiles, TRUE);
        g_ptr_array_free(app->active_plates, TRUE);
        g_free(app);
        g_application_quit(G_APPLICATION(gapp));
        return;
    }
    g_free(ui_path);
    app->stats_days = g_array_new(FALSE, FALSE, sizeof(time_t));
    app->window = W("main_window");
    gtk_window_set_application(GTK_WINDOW(app->window), gapp);
    load_css();

    /* 2. data files live in the user data dir (works wherever the exe is launched from) */
    char *dir = g_build_filename(g_get_user_data_dir(), "smart-parking", NULL);
    g_mkdir_with_parents(dir, 0755);
    snprintf(app->cfg_path, sizeof app->cfg_path, "%s%sparking.cfg", dir, G_DIR_SEPARATOR_S);
    snprintf(app->hist_path, sizeof app->hist_path, "%s%shistory.dat", dir, G_DIR_SEPARATOR_S);
    snprintf(app->subscriptions_path, sizeof app->subscriptions_path, "%s%svip-subscriptions.txt", dir, G_DIR_SEPARATOR_S);
    g_free(dir);

    /* 3. configuration + parking */
    bool first_run = !storage_load_config(app->cfg_path, &app->cfg);
    app->pm = park_new(&app->cfg);
    if (!app->pm) {                                   /* corrupted config file -> defaults */
        park_config_default(&app->cfg);
        app->pm = park_new(&app->cfg);
        first_run = true;
    }
    park_set_history_file(app->pm, app->hist_path);
    park_set_subscriptions_file(app->pm, app->subscriptions_path);
    storage_load_history(app->hist_path, app->pm);
    if (storage_load_subscriptions(app->subscriptions_path, app->pm) < 0)
        g_warning("Could not load VIP subscriptions from %s", app->subscriptions_path);

    /* 4. vehicle-type dropdown: only leaf types from the current hierarchy */
    const char *names[VTYPE_ACTIVE_COUNT + 1];
    for (int i = 0; i < VTYPE_ACTIVE_COUNT; i++) names[i] = vtype_name(VTYPE_ACTIVE_START + i);
    names[VTYPE_ACTIVE_COUNT] = NULL;
    GtkStringList *model = gtk_string_list_new(names);
    gtk_drop_down_set_model(GTK_DROP_DOWN(W("dropdown_vtype")), G_LIST_MODEL(model));
    g_object_unref(model);

    /* 5. signals */
    CONNECT("btn_checkin", "clicked", on_checkin);
    CONNECT("btn_reserve", "clicked", on_reserve);
    CONNECT("btn_clockin", "clicked", on_clockin);
    CONNECT("btn_guide", "clicked", on_guide);
    CONNECT("btn_checkout", "clicked", on_checkout);
    CONNECT("btn_pop_queue", "clicked", on_pop_queue);
    CONNECT("btn_refresh", "clicked", on_refresh);
    CONNECT("btn_time", "clicked", on_time);
    CONNECT("btn_apply_pricing", "clicked", on_apply_pricing);
    CONNECT("btn_apply_layout", "clicked", on_apply_layout);
    CONNECT("entry_exit_plate", "changed", on_exit_plate_changed);
    g_signal_connect(W("dropdown_recent_customer"), "notify::selected",
                     G_CALLBACK(on_recent_customer_changed), app);
    g_signal_connect(W("dropdown_active_vehicles"), "notify::selected",
                     G_CALLBACK(on_active_vehicle_changed), app);
    g_signal_connect(W("dropdown_stats_date"), "notify::selected", G_CALLBACK(on_stats_day_changed), app);
    g_signal_connect(app->window, "destroy", G_CALLBACK(on_window_destroy), app);

    update_web(app);

    cfg_to_widgets(app);
    rebuild_grids(app);
    refresh(app);
    app->timer = g_timeout_add_seconds(1, on_tick, app);

    if (first_run) {
        gtk_stack_set_visible_child_name(GTK_STACK(W("main_stack")), "page_settings");
        cfg_msg(app, "Welcome! Define your blocks, the VIP / accessibility spaces and the prices, then press the buttons below. "
                     "Defaults are pre-filled.");
    }
    gtk_window_present(GTK_WINDOW(app->window));
}
