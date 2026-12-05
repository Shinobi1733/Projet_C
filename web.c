#include "web.h"
#include "storage.h"
#include "vtype.h"
#include <stdio.h>
#include <string.h>

static GSocketService *service;
static WebGetPm get_pm_fn;
static void *get_pm_data;

/* ------------------------------------------------------------------ JSON helpers */
static void js_str(GString *g, const char *s) {
    g_string_append_c(g, '"');
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') g_string_append_printf(g, "\\%c", c);
        else if (c < 0x20) g_string_append_printf(g, "\\u%04x", c);
        else g_string_append_c(g, (char)c);
    }
    g_string_append_c(g, '"');
}

static void js_reply(GString *g, bool ok, const char *msg, const char *code) {
    g_string_append_printf(g, "{\"ok\":%s,\"code\":", ok ? "true" : "false");
    js_str(g, code);
    g_string_append(g, ",\"msg\":");
    js_str(g, msg);
    g_string_append_c(g, '}');
}

static void js_bill(GString *g, const Bill *b) {
    g_string_append_printf(g, "{\"offset\":%.3f,\"usage\":%.3f,\"fines\":%.3f,\"amount\":%.3f,\"prepaid\":%.3f,\"due\":%.3f,\"seconds\":%ld}",
                           b->offset, b->usage, b->fines, b->amount, b->prepaid, b->due, b->seconds);
}

static const char *state_code(VehicleState s) {
    switch (s) {
        case STATE_QUEUED: return "queued";
        case STATE_SEARCHING: return "searching";
        case STATE_WRONG_PLACE: return "wrong";
        case STATE_SECURITY: return "security";
        case STATE_RESERVED: return "reserved";
        case STATE_PARKED: return "parked";
        default: return "none";
    }
}

/* ------------------------------------------------------------------ request -> VehicleInfo */
static const char *P(GHashTable *q, const char *k) {
    const char *v = q ? g_hash_table_lookup(q, k) : NULL;
    return v ? v : "";
}

static bool has_card_reference(const char *card) {
    if (!card || strlen(card) > 23) return false;
    for (; *card; card++) {
        if (!g_ascii_isspace((guchar)*card)) return true;
    }
    return false;
}

static void read_info(ParkingManager *pm, GHashTable *q, VehicleInfo *i) {
    memset(i, 0, sizeof *i);
    snprintf(i->user_id, sizeof i->user_id, "%s", P(q, "uid"));
    snprintf(i->matricule, sizeof i->matricule, "%s", P(q, "plate"));
    i->vehicule_type = *P(q, "vt") ? atoi(P(q, "vt")) : -1;
    i->user_type = park_vip_is_active(pm, i->user_id) ? USER_VIP : USER_NORMAL;
    i->user_state = !strcmp(P(q, "acc"), "1") ? USER_ACCESSIBILITY : USER_STANDARD;
    i->accepts_terms = !strcmp(P(q, "terms"), "1");
    i->has_phone = true;                                   /* the customer uses the phone app */
    if (*P(q, "card")) { i->pay = PAY_CARD; snprintf(i->card_id, sizeof i->card_id, "%s", P(q, "card")); }
}

/* ------------------------------------------------------------------ endpoints */
static void api_membership(ParkingManager *pm, GHashTable *q, GString *out) {
    g_string_append_printf(out, "{\"active\":%s,\"monthly_fee\":%.3f}",
                           park_vip_is_active(pm, P(q, "uid")) ? "true" : "false",
                           pm->vip_monthly_fee);
}

static void api_subscribe(ParkingManager *pm, GHashTable *q, GString *out) {
    const char *uid = P(q, "uid");
    const char *plate = P(q, "plate");
    if (strcmp(P(q, "pay"), "card") != 0 || !has_card_reference(P(q, "card"))) {
        js_reply(out, false, "Choose card payment and enter a card reference to subscribe to VIP.", "card_required");
        return;
    }
    char previous_plate[PLATE_LEN] = "";
    bool was_active = false;
    for (unsigned i = 0; i < list_size(pm->vip_subscriptions); i++) {
        const VipSubscription *sub = list_get(pm->vip_subscriptions, i);
        if (!strcmp(sub->user_id, uid)) {
            was_active = true;
            snprintf(previous_plate, sizeof previous_plate, "%s", sub->matricule);
            break;
        }
    }
    if (!park_vip_subscribe(pm, uid, plate)) {
        js_reply(out, false, "Enter a valid user ID and vehicle plate.", "invalid");
        return;
    }
    if (!storage_save_subscriptions(pm->subscriptions_path, pm)) {
        if (was_active) park_vip_subscribe(pm, uid, previous_plate);
        else park_vip_cancel(pm, uid);
        js_reply(out, false, "Could not save your VIP subscription. Please try again.", "storage");
        return;
    }
    g_string_append_printf(out, "{\"ok\":true,\"code\":\"subscribed\",\"msg\":\"VIP subscription active at %.3f TND per month.\","
                               "\"active\":true,\"monthly_fee\":%.3f}",
                           pm->vip_monthly_fee, pm->vip_monthly_fee);
}

static void api_cancel_subscription(ParkingManager *pm, GHashTable *q, GString *out) {
    const char *uid = P(q, "uid");
    char previous_plate[PLATE_LEN] = "";
    for (unsigned i = 0; i < list_size(pm->vip_subscriptions); i++) {
        const VipSubscription *sub = list_get(pm->vip_subscriptions, i);
        if (!strcmp(sub->user_id, uid)) {
            snprintf(previous_plate, sizeof previous_plate, "%s", sub->matricule);
            break;
        }
    }
    if (!park_vip_cancel(pm, uid)) {
        js_reply(out, false, "No active VIP subscription was found.", "not_subscribed");
        return;
    }
    if (!storage_save_subscriptions(pm->subscriptions_path, pm)) {
        park_vip_subscribe(pm, uid, previous_plate);
        js_reply(out, false, "Could not save your cancellation. Please try again.", "storage");
        return;
    }
    js_reply(out, true, "VIP subscription cancelled.", "cancelled");
}

static void api_signin(ParkingManager *pm, GHashTable *q, GString *out) {
    VehicleInfo info;
    read_info(pm, q, &info);
    vehicule *v;
    switch (park_check_in(pm, &info, &v)) {
        case ENQ_OK: js_reply(out, true, "You joined the queue.", "queued"); break;
        case ENQ_FULL: js_reply(out, false, "The queue is full: wait outside or leave.", "full"); break;
        case ENQ_DUPLICATE: js_reply(out, false, "This vehicle is already in the parking.", "duplicate"); break;
        case ENQ_UNSERVICEABLE: js_reply(out, false, "Sorry, the parking has no place that can serve you.", "unserviceable"); break;
        case ENQ_INVALID: js_reply(out, false, "Invalid profile data.", "invalid"); break;
        default: js_reply(out, false, "Server error.", "error"); break;
    }
}

static void api_reserve(ParkingManager *pm, GHashTable *q, GString *out) {
    VehicleInfo info;
    read_info(pm, q, &info);
    vehicule *v;
    switch (park_reserve(pm, &info, NULL, &v)) {
        case RES_OK: js_reply(out, true, "Place reserved: billing has started.", "reserved"); break;
        case RES_NOT_VIP: js_reply(out, false, "Only VIP customers can reserve.", "not_vip"); break;
        case RES_DUPLICATE: js_reply(out, false, "This vehicle is already in the parking.", "duplicate"); break;
        case RES_NO_SPACE: js_reply(out, false, "No place available for you right now.", "no_space"); break;
        default: js_reply(out, false, "Server error.", "error"); break;
    }
}

static void api_status(ParkingManager *pm, GHashTable *q, GString *out) {
    ParkStats st;
    park_stats(pm, &st);
    vehicule *v = park_find(pm, P(q, "plate"));
    g_string_append_printf(out, "{\"found\":%s,\"free\":%d,\"vip_queue\":%d,\"visitor_queue\":%d,\"subscribed\":%s,"
                               "\"monthly_fee\":%.3f",
                           v ? "true" : "false", st.free_total, st.vip_queue, st.visitor_queue,
                           park_vip_is_active(pm, P(q, "uid")) ? "true" : "false", pm->vip_monthly_fee);
    if (v) {
        char id[SPACE_ID_LEN] = "-";
        if (v->chosen_space) park_space_id(&pm->blocks[v->chosen_space->block_idx], v->chosen_space, id);
        Bill b = park_estimate(pm, v);
        g_string_append_printf(out, ",\"state\":\"%s\",\"vip\":%s,\"queue_pos\":%d,\"space\":\"%s\",\"attempts\":%d,\"fines\":%.3f,"
                                    "\"tolerance_left\":%ld,\"expires_in\":%ld,\"bill\":",
                               state_code(v->state), v->user_type == USER_VIP ? "true" : "false", park_queue_position(pm, v), id,
                               v->wrong_attempts, v->fines,
                               (v->state == STATE_SEARCHING || v->state == STATE_WRONG_PLACE) ? park_tolerance_left(pm, v) : 0L,
                               (long)(v->entry_date + (time_t)pm->reserve_timeout_min * 60 - park_now(pm)));
        js_bill(out, &b);
    }
    g_string_append_c(out, '}');
}

static void api_grid(ParkingManager *pm, GHashTable *q, GString *out) {
    vehicule *me = park_find(pm, P(q, "plate"));
    g_string_append(out, "{\"blocks\":[");
    for (int b = 0; b < pm->num_blocks; b++) {
        const block *blk = &pm->blocks[b];
        g_string_append_printf(out, "%s{\"letter\":\"%c\",\"lines\":%d,\"cols\":%d,\"cells\":[", b ? "," : "", blk->block_letter,
                               blk->block_lines, blk->block_cols);
        for (int r = 0; r < blk->block_lines; r++)
            for (int c = 0; c < blk->block_cols; c++) {
                const space *sp = &blk->espace[r][c];
                char id[SPACE_ID_LEN];
                park_space_id(blk, sp, id);
                bool acc = sp->space_state == USER_ACCESSIBILITY, vip = sp->space_type == USER_VIP;
                g_string_append_printf(out, "%s{\"id\":\"%s\",\"k\":\"%s\",\"busy\":%s,\"mine\":%s,\"wrong\":%s}",
                                       (r || c) ? "," : "", id, vip ? (acc ? "vipacc" : "vip") : (acc ? "acc" : "std"),
                                       sp->voiture ? "true" : "false", (me && sp->voiture == me) ? "true" : "false",
                                       (me && sp->voiture == me && me->state == STATE_WRONG_PLACE) ? "true" : "false");
            }
        g_string_append(out, "]}");
    }
    g_string_append(out, "]}");
}

static void api_take(ParkingManager *pm, GHashTable *q, GString *out) {
    char why[96];
    TakeResult r = park_take_place(pm, P(q, "plate"), P(q, "space"), why, sizeof why);
    vehicule *v = park_find(pm, P(q, "plate"));
    char msg[160];
    switch (r) {
        case TP_OK: js_reply(out, true, "Place taken. Your stay has started.", "ok"); break;
        case TP_WRONG:
            snprintf(msg, sizeof msg, "WARNING: %s Choose another place (%d/3).", why, v ? v->wrong_attempts : 0);
            js_reply(out, false, msg, "wrong");
            break;
        case TP_SECURITY: js_reply(out, false, "Three wrong places: security was sent and a fee was charged.", "security"); break;
        case TP_OCCUPIED: js_reply(out, false, "This place is already taken.", "occupied"); break;
        case TP_NO_SUCH_SPACE: js_reply(out, false, "Unknown place.", "no_space"); break;
        default: js_reply(out, false, "You are not looking for a place right now.", "state"); break;
    }
}

static void api_leave(ParkingManager *pm, GHashTable *q, GString *out) {
    Bill b;
    if (!park_checkout(pm, P(q, "plate"), &b)) { js_reply(out, false, "Vehicle not found.", "not_found"); return; }
    char msg[128];
    snprintf(msg, sizeof msg, b.amount > 0 ? "Goodbye! Total %.3f TND, to pay now: %.3f TND." : "You left the queue.", b.amount, b.due);
    js_reply(out, true, msg, "left");
}

static void api_security(ParkingManager *pm, GHashTable *q, GString *out) {
    if (!strcmp(P(q, "choice"), "stay")) {
        if (park_guide(pm, P(q, "plate"), NULL) == PL_OK) js_reply(out, true, "Security guided you to a place.", "guided");
        else js_reply(out, false, "No place available for you.", "no_space");
    } else api_leave(pm, q, out);
}

/* ------------------------------------------------------------------ HTTP plumbing */
static void send_response(GSocketConnection *conn, int status, const char *ctype, const char *body, gsize len) {
    char *head = g_strdup_printf("HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %" G_GSIZE_FORMAT
                                 "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                                 status, status == 200 ? "OK" : "Not Found", ctype, len);
    GOutputStream *os = g_io_stream_get_output_stream(G_IO_STREAM(conn));
    g_output_stream_write_all(os, head, strlen(head), NULL, NULL, NULL);
    if (len) g_output_stream_write_all(os, body, len, NULL, NULL, NULL);
    g_free(head);
}

static void send_resource(GSocketConnection *conn, const char *path, const char *ctype) {
    GError *error = NULL;
    GBytes *resource = g_resources_lookup_data(path, G_RESOURCE_LOOKUP_FLAGS_NONE, &error);
    if (resource) {
        gsize n;
        const char *data = g_bytes_get_data(resource, &n);
        send_response(conn, 200, ctype, data, n);
        g_bytes_unref(resource);
    } else {
        g_warning("Could not load embedded web resource %s: %s", path,
                  error ? error->message : "unknown error");
        send_response(conn, 404, "text/plain", "Missing resource", 16);
        if (error) g_error_free(error);
    }
}

static void handle_request(GSocketConnection *conn, const char *request) {
    char method[8] = "", target[512] = "";
    if (sscanf(request, "%7s %511s", method, target) != 2 || strcmp(method, "GET") != 0) {
        send_response(conn, 404, "text/plain", "Not found", 9);
        return;
    }
    char *query = strchr(target, '?');
    if (query) *query++ = '\0';
    GHashTable *params = query ? g_uri_parse_params(query, -1, "&", G_URI_PARAMS_WWW_FORM, NULL) : NULL;
    ParkingManager *pm = get_pm_fn ? get_pm_fn(get_pm_data) : NULL;

    if (!strcmp(target, "/") || !strcmp(target, "/index.html")) {
        send_resource(conn, "/parking/index.html", "text/html; charset=utf-8");
    } else if (!strcmp(target, "/styles.css")) {
        send_resource(conn, "/parking/styles.css", "text/css; charset=utf-8");
    } else if (!strcmp(target, "/app.js")) {
        send_resource(conn, "/parking/app.js", "application/javascript; charset=utf-8");
    } else if (pm && g_str_has_prefix(target, "/api/")) {
        const char *ep = target + 5;
        GString *out = g_string_new(NULL);
        if (!strcmp(ep, "tree")) { char *j = vtype_json(); g_string_append(out, j ? j : "null"); free(j); }
        else if (!strcmp(ep, "membership")) api_membership(pm, params, out);
        else if (!strcmp(ep, "subscribe")) api_subscribe(pm, params, out);
        else if (!strcmp(ep, "cancel-vip")) api_cancel_subscription(pm, params, out);
        else if (!strcmp(ep, "signin")) api_signin(pm, params, out);
        else if (!strcmp(ep, "reserve")) api_reserve(pm, params, out);
        else if (!strcmp(ep, "status")) api_status(pm, params, out);
        else if (!strcmp(ep, "grid")) api_grid(pm, params, out);
        else if (!strcmp(ep, "take")) api_take(pm, params, out);
        else if (!strcmp(ep, "leave")) api_leave(pm, params, out);
        else if (!strcmp(ep, "security")) api_security(pm, params, out);
        else if (!strcmp(ep, "clockin")) {
            bool ok = park_clock_in(pm, P(params, "plate"));
            js_reply(out, ok, ok ? "Welcome! Reservation honoured." : "No reservation found.", ok ? "ok" : "none");
        } else js_reply(out, false, "Unknown endpoint.", "unknown");
        send_response(conn, 200, "application/json; charset=utf-8", out->str, out->len);
        g_string_free(out, TRUE);
    } else send_response(conn, 404, "text/plain", "Not found", 9);
    if (params) g_hash_table_unref(params);
}

typedef struct { GSocketConnection *conn; char buf[8192]; gsize len; } Req;

static void req_done(Req *r) {
    g_io_stream_close(G_IO_STREAM(r->conn), NULL, NULL);
    g_object_unref(r->conn);
    g_free(r);
}

static void on_read(GObject *src, GAsyncResult *res, gpointer data) {
    Req *r = data;
    gssize n = g_input_stream_read_finish(G_INPUT_STREAM(src), res, NULL);
    if (n <= 0) { req_done(r); return; }
    r->len += (gsize)n;
    r->buf[r->len] = '\0';
    if (strstr(r->buf, "\r\n\r\n") == NULL && r->len < sizeof r->buf - 1) {        /* headers not complete yet */
        g_input_stream_read_async(G_INPUT_STREAM(src), r->buf + r->len, sizeof r->buf - 1 - r->len, G_PRIORITY_DEFAULT, NULL, on_read, r);
        return;
    }
    handle_request(r->conn, r->buf);
    req_done(r);
}

static gboolean on_incoming(GSocketService *s, GSocketConnection *conn, GObject *source, gpointer data) {
    (void)s; (void)source; (void)data;
    Req *r = g_new0(Req, 1);
    r->conn = g_object_ref(conn);
    GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(conn));
    g_input_stream_read_async(in, r->buf, sizeof r->buf - 1, G_PRIORITY_DEFAULT, NULL, on_read, r);   /* never blocks the GUI */
    return TRUE;
}

gboolean web_start(guint16 port, gboolean lan, WebGetPm get_pm, void *user_data, GError **error) {
    if (service) return TRUE;
    get_pm_fn = get_pm;
    get_pm_data = user_data;
    service = g_socket_service_new();
    GInetAddress *lo = lan ? g_inet_address_new_any(G_SOCKET_FAMILY_IPV4) : g_inet_address_new_loopback(G_SOCKET_FAMILY_IPV4);
    GSocketAddress *addr = g_inet_socket_address_new(lo, port);
    gboolean ok = g_socket_listener_add_address(G_SOCKET_LISTENER(service), addr, G_SOCKET_TYPE_STREAM,
                                                G_SOCKET_PROTOCOL_TCP, NULL, NULL, error);
    g_object_unref(addr);
    g_object_unref(lo);
    if (!ok) { g_object_unref(service); service = NULL; return FALSE; }
    g_signal_connect(service, "incoming", G_CALLBACK(on_incoming), NULL);
    g_socket_service_start(service);
    return TRUE;
}

void web_stop(void) {
    if (!service) return;
    g_socket_service_stop(service);
    g_socket_listener_close(G_SOCKET_LISTENER(service));
    g_object_unref(service);
    service = NULL;
}

/* Which local address would be used to reach the network? A UDP "connect" sends no packet:
 * it only makes the OS pick the outgoing interface, whose address we then read. */
char *web_lan_address(void) {
    char *result = NULL;
    GSocket *s = g_socket_new(G_SOCKET_FAMILY_IPV4, G_SOCKET_TYPE_DATAGRAM, G_SOCKET_PROTOCOL_UDP, NULL);
    if (s == NULL) return NULL;
    GInetAddress *remote = g_inet_address_new_from_string("192.0.2.1");     /* TEST-NET, never contacted */
    GSocketAddress *to = g_inet_socket_address_new(remote, 9);
    if (g_socket_connect(s, to, NULL, NULL)) {
        GSocketAddress *local = g_socket_get_local_address(s, NULL);
        if (local) {
            result = g_inet_address_to_string(g_inet_socket_address_get_address(G_INET_SOCKET_ADDRESS(local)));
            g_object_unref(local);
            if (result && g_str_has_prefix(result, "0.")) { g_free(result); result = NULL; }
        }
    }
    g_object_unref(to);
    g_object_unref(remote);
    g_object_unref(s);
    return result;
}
