#include "park.h"
#include "vtype.h"
#include "storage.h"

#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define JOURNAL_KEEP     200
#define MAX_WRONG_TRIES  3     /* consecutive wrong places before security is sent */

/* ====================================================================
 *  Blocks (dynamic 2D matrix - Chapitre 4)
 * ==================================================================== */
block create_block(char letter, int lines, int cols) {
    block b;
    b.block_letter = letter;
    b.block_lines = lines;
    b.block_cols = cols;
    b.espace = calloc((size_t)lines, sizeof(space *));
    if (b.espace == NULL) return b;
    for (int i = 0; i < lines; i++) {
        b.espace[i] = calloc((size_t)cols, sizeof(space));
        if (b.espace[i] == NULL) { free_block(&b); return b; }
        for (int j = 0; j < cols; j++) {
            b.espace[i][j].row = i;
            b.espace[i][j].col = j;
            b.espace[i][j].space_type = USER_NORMAL;
            b.espace[i][j].space_state = USER_STANDARD;
            b.espace[i][j].voiture = NULL;
        }
    }
    return b;
}

void free_block(block *b) {
    if (b == NULL || b->espace == NULL) return;
    for (int i = 0; i < b->block_lines; i++) free(b->espace[i]);   /* free(NULL) is safe */
    free(b->espace);
    b->espace = NULL;
}

void park_space_id(const block *b, const space *sp, char out[SPACE_ID_LEN]) {
    unsigned n = (unsigned)(sp->row * b->block_cols + sp->col + 1) % 1000u;   /* max 30x30 = 900 */
    snprintf(out, SPACE_ID_LEN, "%c%02u", b->block_letter, n);
}

space *park_find_space(const ParkingManager *pm, const char *id) {
    if (pm == NULL || id == NULL) return NULL;
    while (isspace((unsigned char)*id)) id++;
    if (!isalpha((unsigned char)*id) || !isdigit((unsigned char)id[1])) return NULL;
    char letter = (char)toupper((unsigned char)*id);
    int n = atoi(id + 1);
    for (int i = 0; i < pm->num_blocks; i++) {
        const block *b = &pm->blocks[i];
        if (b->block_letter != letter) continue;
        if (n < 1 || n > b->block_lines * b->block_cols) return NULL;
        return &b->espace[(n - 1) / b->block_cols][(n - 1) % b->block_cols];
    }
    return NULL;
}

/* ====================================================================
 *  Counters of free spaces
 * ==================================================================== */
static int *counter_for(ParkingManager *pm, UserType t, UserState s) {
    if (t == USER_VIP) return s == USER_ACCESSIBILITY ? &pm->favs : &pm->fvs;
    return s == USER_ACCESSIBILITY ? &pm->faes : &pm->fes;
}

void park_recount(ParkingManager *pm) {
    pm->fvs = pm->favs = pm->fes = pm->faes = 0;
    for (int b = 0; b < pm->num_blocks; b++)
        for (int r = 0; r < pm->blocks[b].block_lines; r++)
            for (int c = 0; c < pm->blocks[b].block_cols; c++) {
                space *sp = &pm->blocks[b].espace[r][c];
                if (sp->voiture == NULL) (*counter_for(pm, sp->space_type, sp->space_state))++;
            }
}

int park_total_spaces(const ParkingManager *pm) {
    int n = 0;
    for (int b = 0; b < pm->num_blocks; b++) n += pm->blocks[b].block_lines * pm->blocks[b].block_cols;
    return n;
}

int park_vehicles_inside(const ParkingManager *pm) {
    return (int)tree_size(pm->registry);
}

/* ====================================================================
 *  Time / journal (module C)
 * ==================================================================== */
time_t park_now(const ParkingManager *pm) { return time(NULL) + pm->time_shift; }
void park_advance_time(ParkingManager *pm, long seconds) { pm->time_shift += seconds; }

static void journal_trim(ParkingManager *pm) {
    unsigned n = stack_size(pm->journal);
    JournalEntry **tmp = malloc(n * sizeof *tmp);
    if (tmp == NULL) return;
    for (unsigned i = 0; i < n; i++) tmp[i] = stack_pop(pm->journal);        /* newest first */
    for (unsigned i = JOURNAL_KEEP; i < n; i++) free(tmp[i]);                /* drop the oldest */
    for (int i = JOURNAL_KEEP - 1; i >= 0; i--) stack_push(pm->journal, tmp[i]);
    free(tmp);
}

void park_log(ParkingManager *pm, const char *fmt, ...) {
    if (pm == NULL || pm->journal == NULL) return;
    JournalEntry *e = malloc(sizeof *e);
    if (e == NULL) return;
    e->t = park_now(pm);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->msg, sizeof e->msg, fmt, ap);
    va_end(ap);
    if (!stack_push(pm->journal, e)) { free(e); return; }
    if (stack_size(pm->journal) > 2 * JOURNAL_KEEP) journal_trim(pm);
}

void park_journal_foreach(ParkingManager *pm, int max, journal_fn fn, void *user_data) {
    unsigned n = stack_size(pm->journal);
    if (max >= 0 && (unsigned)max < n) n = (unsigned)max;
    JournalEntry **tmp = malloc((n ? n : 1) * sizeof *tmp);
    if (tmp == NULL) return;
    for (unsigned i = 0; i < n; i++) tmp[i] = stack_pop(pm->journal);
    for (unsigned i = 0; i < n; i++) fn(tmp[i], user_data);
    for (int i = (int)n - 1; i >= 0; i--) stack_push(pm->journal, tmp[i]);   /* restore the stack */
    free(tmp);
}

/* ====================================================================
 *  Placement rules  (park_structure.md)
 * ==================================================================== */
/* Preference rank of a FREE space for a vehicle: 0 = best, -1 = forbidden.
 * *borrow = true when a visitor space has to be lent to a VIP. */
static int placement_rank(const vehicule *v, const space *sp, bool *borrow) {
    *borrow = false;
    bool acc_sp = sp->space_state == USER_ACCESSIBILITY;
    bool acc_v = v->user_state == USER_ACCESSIBILITY;
    bool vip_sp = sp->space_type == USER_VIP;

    if (acc_sp && !acc_v) return -1;              /* nobody else may use an accessibility space */
    if (v->user_type == USER_NORMAL) {
        if (vip_sp) return -1;                     /* visitors never use VIP spaces */
        if (!acc_v) return 0;
        if (acc_sp) return 0;
        return v->accepts_terms ? 1 : -1;          /* accessibility visitor on a standard space: T&C */
    }
    if (acc_v) {                                   /* accessibility VIP */
        if (acc_sp) { if (vip_sp) return 0; *borrow = true; return 1; }
        if (!v->accepts_terms) return -1;
        if (vip_sp) return 2;
        *borrow = true;
        return 3;
    }
    if (vip_sp) return 0;                          /* standard VIP */
    *borrow = true;
    return 1;
}

bool park_can_use(const vehicule *v, const space *sp) {
    bool b;
    return placement_rank(v, sp, &b) >= 0;
}

static space *find_best(ParkingManager *pm, const vehicule *v, bool *borrow_out) {
    space *best = NULL;
    int best_rank = INT_MAX;
    bool best_borrow = false;
    for (int b = 0; b < pm->num_blocks; b++)
        for (int r = 0; r < pm->blocks[b].block_lines; r++)
            for (int c = 0; c < pm->blocks[b].block_cols; c++) {
                space *sp = &pm->blocks[b].espace[r][c];
                if (sp->voiture != NULL) continue;
                bool borrow;
                int rank = placement_rank(v, sp, &borrow);
                if (rank < 0 || rank >= best_rank) continue;
                best = sp; best_rank = rank; best_borrow = borrow;
                if (rank == 0) goto done;
            }
done:
    *borrow_out = best_borrow;
    return best;
}

/* sign_in.md: a customer nobody could EVER serve (whatever is free) is discarded at once */
static bool can_ever_serve(const ParkingManager *pm, const vehicule *v) {
    for (int b = 0; b < pm->num_blocks; b++)
        for (int r = 0; r < pm->blocks[b].block_lines; r++)
            for (int c = 0; c < pm->blocks[b].block_cols; c++) {
                bool borrow;
                if (placement_rank(v, &pm->blocks[b].espace[r][c], &borrow) >= 0) return true;
            }
    return false;
}

static const char *wrong_reason(const vehicule *v, const space *sp) {
    if (sp->space_state == USER_ACCESSIBILITY && v->user_state != USER_ACCESSIBILITY)
        return "This place is reserved for accessibility users.";
    if (v->user_type == USER_NORMAL && sp->space_type == USER_VIP)
        return "This place is reserved for VIP customers.";
    if (v->user_state == USER_ACCESSIBILITY && !v->accepts_terms && sp->space_state == USER_STANDARD)
        return "Accept the terms & conditions to use a standard place.";
    return "This place does not match your customer type.";
}

/* take_a_place.md: "pick a random free visitor space" */
static space *pick_random_free(ParkingManager *pm, UserType t, UserState s) {
    space *pick = NULL;
    int seen = 0;
    for (int b = 0; b < pm->num_blocks; b++)
        for (int r = 0; r < pm->blocks[b].block_lines; r++)
            for (int c = 0; c < pm->blocks[b].block_cols; c++) {
                space *sp = &pm->blocks[b].espace[r][c];
                if (sp->voiture != NULL || sp->space_type != t || sp->space_state != s) continue;
                if (rand() % ++seen == 0) pick = sp;            /* reservoir sampling */
            }
    return pick;
}

/* A VIP took a VIP space: one free visitor space of the same state is converted to VIP so the
 * VIP stock stays constant  (fes-- ; fvs++  resp. faes-- ; favs++). */
static void replenish_vip(ParkingManager *pm, UserState s) {
    space *c = pick_random_free(pm, USER_NORMAL, s);
    if (c == NULL) return;                                       /* no visitor space left: fvs-- stays */
    (*counter_for(pm, USER_NORMAL, s))--;
    c->space_type = USER_VIP;
    c->borrowed = true;
    (*counter_for(pm, USER_VIP, s))++;
}

static void begin_billing(ParkingManager *pm, vehicule *v, time_t start) {
    v->seg_start = start;
    v->seg_price = pm->hour_price;
    v->offset_fee = pm->offset;
    v->carry = 0;
    v->charged = 0;
    v->offset_charged = false;
}

/* take_a_place.md counter rules */
static void occupy(ParkingManager *pm, vehicule *v, space *sp, bool borrow, VehicleState st) {
    (*counter_for(pm, sp->space_type, sp->space_state))--;       /* the space leaves its CURRENT free category */
    if (borrow) {                                                /* VIP on a visitor space: it becomes VIP */
        sp->space_type = USER_VIP;
        sp->borrowed = true;
    } else if (v->user_type == USER_VIP && sp->space_type == USER_VIP) {
        replenish_vip(pm, sp->space_state);
    }
    sp->voiture = v;
    v->chosen_space = sp;
    v->chosen_block_letter = pm->blocks[sp->block_idx].block_letter;
    v->state = st;
    v->wrong_attempts = 0;
    time_t now = park_now(pm);
    if (st == STATE_PARKED) {
        v->clock_in_date = now;
        if (!v->was_reserved) begin_billing(pm, v, now);          /* reservations bill from reservation time */
    }
}

static void release_space(ParkingManager *pm, space *sp) {
    const vehicule *v = sp->voiture;
    bool vip_user = v != NULL && v->user_type == USER_VIP;
    if (sp->borrowed) {                                          /* visitor space lent to a VIP: give it back */
        sp->space_type = USER_NORMAL;
        sp->borrowed = false;
        sp->voiture = NULL;
        (*counter_for(pm, sp->space_type, sp->space_state))++;
        return;
    }
    sp->voiture = NULL;
    (*counter_for(pm, sp->space_type, sp->space_state))++;
    if (vip_user && sp->space_type == USER_VIP) {                /* undo the replenishment made on arrival */
        for (int b = 0; b < pm->num_blocks; b++)
            for (int r = 0; r < pm->blocks[b].block_lines; r++)
                for (int c = 0; c < pm->blocks[b].block_cols; c++) {
                    space *o = &pm->blocks[b].espace[r][c];
                    if (o->voiture == NULL && o->borrowed && o->space_state == sp->space_state) {
                        (*counter_for(pm, USER_VIP, o->space_state))--;
                        o->space_type = USER_NORMAL;
                        o->borrowed = false;
                        (*counter_for(pm, USER_NORMAL, o->space_state))++;
                        return;
                    }
                }
    }
}

/* a vehicle standing on a forbidden place: physically there, but nothing is converted */
static void stand_on(ParkingManager *pm, vehicule *v, space *sp) {
    (*counter_for(pm, sp->space_type, sp->space_state))--;
    sp->voiture = v;
    v->chosen_space = sp;
    v->chosen_block_letter = pm->blocks[sp->block_idx].block_letter;
    v->state = STATE_WRONG_PLACE;
}
static void leave_wrong_place(ParkingManager *pm, vehicule *v) {
    if (v->state != STATE_WRONG_PLACE || v->chosen_space == NULL) return;
    v->chosen_space->voiture = NULL;
    (*counter_for(pm, v->chosen_space->space_type, v->chosen_space->space_state))++;
    v->chosen_space = NULL;
}

PlaceResult park_assign(ParkingManager *pm, vehicule *v, space *target, VehicleState st) {
    bool borrow;
    space *sp = target;
    if (sp != NULL) {
        if (sp->voiture != NULL) return PL_OCCUPIED;
        if (placement_rank(v, sp, &borrow) < 0) return PL_FORBIDDEN;
    } else {
        sp = find_best(pm, v, &borrow);
        if (sp == NULL) return PL_NONE;
    }
    occupy(pm, v, sp, borrow, st);
    return PL_OK;
}

/* ====================================================================
 *  Registry helpers
 * ==================================================================== */
static int vehicle_cmp(const void *a, const void *b) {
    return strcmp(((const vehicule *)a)->matricule, ((const vehicule *)b)->matricule);
}

static void normalize_plate(char *dst, const char *src) {
    size_t n = 0;
    for (; *src && n < PLATE_LEN - 1; src++)
        if (!isspace((unsigned char)*src)) dst[n++] = (char)toupper((unsigned char)*src);
    dst[n] = '\0';
}

vehicule *park_find(const ParkingManager *pm, const char *plate) {
    if (pm == NULL || plate == NULL) return NULL;
    vehicule key;
    memset(&key, 0, sizeof key);
    normalize_plate(key.matricule, plate);
    if (key.matricule[0] == '\0') return NULL;
    return tree_find(pm->registry, &key);
}

typedef struct { vehicle_fn fn; void *user; } VehWrap;
static void veh_wrap(void *data, void *user) { VehWrap *w = user; w->fn(data, w->user); }

void park_foreach_vehicle(const ParkingManager *pm, vehicle_fn fn, void *user_data) {
    VehWrap w = { fn, user_data };
    tree_foreach_infix(pm->registry, veh_wrap, &w);
}

static vehicule *make_vehicle(const VehicleInfo *info, time_t now) {
    vehicule *v = calloc(1, sizeof *v);
    if (v == NULL) return NULL;
    snprintf(v->user_id, sizeof v->user_id, "%s", info->user_id);
    normalize_plate(v->matricule, info->matricule);
    snprintf(v->card_id, sizeof v->card_id, "%s", info->card_id);
    v->vehicule_type = info->vehicule_type;
    v->user_type = info->user_type;
    v->user_state = info->user_state;
    v->has_phone = info->has_phone;
    v->accepts_terms = info->accepts_terms;
    v->pay = info->pay;
    v->state = STATE_NONE;
    v->entry_date = now;
    if (!v->has_phone && v->user_type == USER_VIP) {   /* a VIP without phone is just a visitor */
        v->user_type = USER_NORMAL;
        v->downgraded = true;
    }
    return v;
}

static bool info_valid(const VehicleInfo *info) {
    return info != NULL && info->user_id[0] != '\0' && info->matricule[0] != '\0' &&
           info->vehicule_type >= 0 && info->vehicule_type < VTYPE_MAX;
}

/* ====================================================================
 *  Sign-in -> queue   (sign_in.md: instantaneous, either queued or discarded)
 * ==================================================================== */
EnqResult park_check_in(ParkingManager *pm, const VehicleInfo *info, vehicule **out) {
    if (out) *out = NULL;
    if (!info_valid(info)) return ENQ_INVALID;
    vehicule *v = make_vehicle(info, park_now(pm));
    if (v == NULL) return ENQ_NOMEM;
    if (v->matricule[0] == '\0') { free(v); return ENQ_INVALID; }
    if (park_find(pm, v->matricule) != NULL) { free(v); return ENQ_DUPLICATE; }
    if (!can_ever_serve(pm, v)) { free(v); return ENQ_UNSERVICEABLE; }

    bool vip = v->user_type == USER_VIP;
    queue *q = vip ? pm->vip_queue : pm->visitor_queue;
    int cap = vip ? pm->vip_queue_cap : pm->visitor_queue_cap;
    if ((int)queue_size(q) >= cap) { free(v); return ENQ_FULL; }

    if (!tree_insert(pm->registry, v)) { free(v); return ENQ_NOMEM; }
    if (!queue_enqueue(q, v)) {
        tree_delete(pm->registry, v);            /* frees v */
        return ENQ_NOMEM;
    }
    v->state = STATE_QUEUED;
    park_log(pm, "%s %s signed in (%s%s)%s", v->matricule, v->user_id, vip ? "VIP" : "visitor",
             v->user_state == USER_ACCESSIBILITY ? ", accessibility" : "",
             v->downgraded ? " - VIP without phone treated as visitor" : "");
    if (out) *out = v;
    return ENQ_OK;
}

typedef struct { const vehicule *target; int pos; bool found; } PosCtx;

static void pos_visit(void *data, void *user) {
    PosCtx *c = user;
    if (c->found) return;
    c->pos++;
    if (data == c->target) c->found = true;
}

int park_queue_position(const ParkingManager *pm, const vehicule *v) {
    if (v->state != STATE_QUEUED) return 0;
    PosCtx c = { v, 0, false };
    queue_foreach(v->user_type == USER_VIP ? pm->vip_queue : pm->visitor_queue, pos_visit, &c);
    if (!c.found) return 0;
    if (v->user_type == USER_NORMAL) c.pos += (int)queue_size(pm->vip_queue);   /* VIP queue is served first */
    return c.pos;
}

/* ====================================================================
 *  Queue -> inside the parking  (dequeued.md)
 *    phoneless customers are placed by the algorithm,
 *    phone users enter and look for a place themselves (get_added_to_the_place.md)
 * ==================================================================== */
typedef struct { ParkingManager *pm; vehicule *found; } BypassCtx;

static void bypass_probe(void *data, void *user) {
    BypassCtx *c = user;
    bool borrow;
    if (c->found == NULL && find_best(c->pm, data, &borrow) != NULL) c->found = data;
}

static bool admit(ParkingManager *pm, vehicule *v, space *target) {
    if (target != NULL) return park_assign(pm, v, target, STATE_PARKED) == PL_OK;     /* operator guidance */
    if (!v->has_phone) return park_assign(pm, v, NULL, STATE_PARKED) == PL_OK;        /* algorithm */
    bool borrow;
    if (find_best(pm, v, &borrow) == NULL) return false;                              /* nothing could serve him */
    v->state = STATE_SEARCHING;
    v->search_since = park_now(pm);
    v->wrong_attempts = 0;
    return true;
}

static void log_admission(ParkingManager *pm, const vehicule *v, const char *how) {
    char id[SPACE_ID_LEN] = "-";
    if (v->state == STATE_PARKED && v->chosen_space)
        park_space_id(&pm->blocks[v->chosen_space->block_idx], v->chosen_space, id);
    if (v->state == STATE_SEARCHING) park_log(pm, "%s %sadmitted: looking for a place", v->matricule, how);
    else park_log(pm, "%s %sadmitted to %s", v->matricule, how, id);
}

DequeueResult park_dequeue_next(ParkingManager *pm, space *target, vehicule **out) {
    if (out) *out = NULL;
    /* visitors are served only when the VIP queue is empty */
    queue *q = !queue_is_empty(pm->vip_queue) ? pm->vip_queue : pm->visitor_queue;
    vehicule *head = queue_front(q);
    if (head == NULL) return DQ_EMPTY;

    if (admit(pm, head, target)) {
        queue_dequeue(q);
        log_admission(pm, head, "");
        if (out) *out = head;
        return DQ_OK;
    }
    if (target != NULL) return DQ_BAD_TARGET;

    /* head is blocked: the middle lane lets the first serviceable vehicle pass */
    if (pm->bypass_lane) {
        BypassCtx ctx = { pm, NULL };
        queue_foreach(pm->vip_queue, bypass_probe, &ctx);
        if (ctx.found == NULL) queue_foreach(pm->visitor_queue, bypass_probe, &ctx);
        if (ctx.found != NULL && admit(pm, ctx.found, NULL)) {
            queue_remove(ctx.found->user_type == USER_VIP ? pm->vip_queue : pm->visitor_queue, ctx.found);
            log_admission(pm, ctx.found, "(middle lane) ");
            if (out) *out = ctx.found;
            return DQ_OK_BYPASS;
        }
    }
    return DQ_BLOCKED;
}

/* ====================================================================
 *  Module B - place taking, warnings and security (get_added_to_the_place.md)
 * ==================================================================== */
long park_tolerance_left(const ParkingManager *pm, const vehicule *v) {
    return (long)(v->search_since + (time_t)pm->wrong_tolerance_min * 60 - park_now(pm));
}

static void send_security(ParkingManager *pm, vehicule *v, const char *why) {
    leave_wrong_place(pm, v);
    v->state = STATE_SECURITY;
    v->wrong_attempts = 0;
    v->fines += pm->security_fee;
    park_log(pm, "SECURITY sent to %s (%s): fee %.3f TND", v->matricule, why, pm->security_fee);
}

TakeResult park_take_place(ParkingManager *pm, const char *plate, const char *space_id, char *why, size_t why_len) {
    if (why && why_len) why[0] = '\0';
    vehicule *v = park_find(pm, plate);
    if (v == NULL || (v->state != STATE_SEARCHING && v->state != STATE_WRONG_PLACE)) return TP_BAD_STATE;
    space *sp = park_find_space(pm, space_id);
    if (sp == NULL) return TP_NO_SUCH_SPACE;
    if (sp->voiture != NULL && sp->voiture != v) return TP_OCCUPIED;          /* not his fault: no attempt counted */

    bool borrow;
    if (placement_rank(v, sp, &borrow) >= 0) {
        leave_wrong_place(pm, v);
        occupy(pm, v, sp, borrow, STATE_PARKED);
        char id[SPACE_ID_LEN];
        park_space_id(&pm->blocks[sp->block_idx], sp, id);
        park_log(pm, "%s took place %s", v->matricule, id);
        return TP_OK;
    }
    /* wrong place: warning, and he stands there while the timer runs */
    if (why && why_len) snprintf(why, why_len, "%s", wrong_reason(v, sp));
    leave_wrong_place(pm, v);
    v->wrong_attempts++;
    stand_on(pm, v, sp);
    park_log(pm, "%s on a wrong place (%d/%d): warning", v->matricule, v->wrong_attempts, MAX_WRONG_TRIES);
    if (v->wrong_attempts >= MAX_WRONG_TRIES) { send_security(pm, v, "3 wrong places in a row"); return TP_SECURITY; }
    return TP_WRONG;
}

PlaceResult park_guide(ParkingManager *pm, const char *plate, space *target) {
    vehicule *v = park_find(pm, plate);
    if (v == NULL || (v->state != STATE_SEARCHING && v->state != STATE_WRONG_PLACE && v->state != STATE_SECURITY))
        return PL_FORBIDDEN;
    leave_wrong_place(pm, v);
    PlaceResult r = park_assign(pm, v, target, STATE_PARKED);
    if (r == PL_OK) park_log(pm, "%s guided to a place", v->matricule);
    return r;
}

static void timer_cb(void *data, void *user) {
    vehicule *v = data;
    ParkingManager *pm = user;
    if ((v->state == STATE_SEARCHING || v->state == STATE_WRONG_PLACE) && park_tolerance_left(pm, v) <= 0)
        send_security(pm, v, "tolerance time exceeded");
}

/* ====================================================================
 *  Billing  (staying.md):  usage = max(h, h*d),  h = hour price, d = duration in hours
 *  Prices can change from day to day: the stay is cut in day segments, each with its own h.
 * ==================================================================== */
static Bill compute_bill(const ParkingManager *pm, const vehicule *v) {
    Bill b;
    memset(&b, 0, sizeof b);
    b.fines = v->fines;
    if (v->state == STATE_PARKED || v->state == STATE_RESERVED) {
        time_t now = park_now(pm);
        double hrs = (double)(now - v->seg_start) / 3600.0;
        if (hrs < 0) hrs = 0;
        double usage = v->carry + v->seg_price * hrs;
        if (usage < v->seg_price) usage = v->seg_price;                    /* the minimum is one hour */
        b.usage = usage;
        b.offset = v->offset_fee;
        time_t start = v->was_reserved ? v->entry_date : v->clock_in_date;
        b.seconds = (long)(now - start);
        if (b.seconds < 0) b.seconds = 0;
        b.hours = (int)ceil(b.seconds / 3600.0);
        b.prepaid = v->charged;
    }
    b.amount = b.offset + b.usage + b.fines;
    b.due = b.amount - b.prepaid;
    if (b.due < 0) b.due = 0;
    return b;
}

Bill park_estimate(const ParkingManager *pm, const vehicule *v) { return compute_bill(pm, v); }

typedef struct { ParkingManager *pm; time_t boundary; bool charge_cards; double new_price; } SettleCtx;

static void settle_cb(void *data, void *user) {
    vehicule *v = data;
    SettleCtx *c = user;
    if (v->state != STATE_PARKED && v->state != STATE_RESERVED) return;
    double hrs = (double)(c->boundary - v->seg_start) / 3600.0;
    if (hrs < 0) hrs = 0;
    double cost = v->seg_price * hrs;
    v->carry += cost;
    if (c->charge_cards && v->pay == PAY_CARD) {          /* the day is taken from the credit card */
        double amount = cost + (v->offset_charged ? 0.0 : v->offset_fee);
        v->charged += amount;
        v->offset_charged = true;
        c->pm->prepaid_live += amount;
        c->pm->rollover_total += amount;
        park_log(c->pm, "%s: %.3f TND charged to card %s (day closed)", v->matricule, amount, v->card_id);
    }
    v->seg_start = c->boundary;
    v->seg_price = c->new_price;
}

static void settle_all(ParkingManager *pm, time_t boundary, bool charge_cards, double new_price) {
    SettleCtx c = { pm, boundary, charge_cards, new_price };
    tree_foreach_infix(pm->registry, settle_cb, &c);
}

static time_t midnight_after(time_t t) {
    const struct tm *p = localtime(&t);
    if (p == NULL) return t + 86400;
    struct tm tm = *p;
    tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
    tm.tm_mday += 1;
    tm.tm_isdst = -1;
    return mktime(&tm);
}

void park_set_prices(ParkingManager *pm, double offset, double hour_price) {
    if (hour_price != pm->hour_price) settle_all(pm, park_now(pm), false, hour_price);   /* new price from now on */
    pm->offset = offset;
    pm->hour_price = hour_price;
}

void park_tick(ParkingManager *pm) {
    time_t now = park_now(pm);
    while (now >= pm->day_start) {                         /* daily re-initialisation of the timers */
        time_t boundary = pm->day_start;
        settle_all(pm, boundary, true, pm->hour_price);
        pm->day_start = midnight_after(boundary);
    }
    park_expire_reservations(pm);
    tree_foreach_infix(pm->registry, timer_cb, pm);
}

/* ====================================================================
 *  Exit
 * ==================================================================== */
static bool same_day(time_t a, time_t b) {
    struct tm ta, tb;
    const struct tm *p = localtime(&a);        /* static buffer: copy before the next call; NULL if out of range */
    if (p == NULL) return false;
    ta = *p;
    p = localtime(&b);
    if (p == NULL) return false;
    tb = *p;
    return ta.tm_year == tb.tm_year && ta.tm_yday == tb.tm_yday;
}

static void finish_session(ParkingManager *pm, vehicule *v, Bill *bill, int extra_flags) {
    *bill = compute_bill(pm, v);
    v->clock_out_date = park_now(pm);
    bool had_stay = v->state == STATE_PARKED || v->state == STATE_RESERVED;

    if (v->state == STATE_QUEUED) queue_remove(v->user_type == USER_VIP ? pm->vip_queue : pm->visitor_queue, v);
    if (v->state == STATE_RESERVED) list_remove_ptr(pm->reservations, v);
    leave_wrong_place(pm, v);

    if (had_stay || v->fines > 0) {
        SessionRec rec;
        memset(&rec, 0, sizeof rec);
        snprintf(rec.user_id, sizeof rec.user_id, "%s", v->user_id);
        snprintf(rec.matricule, sizeof rec.matricule, "%s", v->matricule);
        snprintf(rec.space_id, sizeof rec.space_id, "-");
        if (had_stay && v->chosen_space)
            park_space_id(&pm->blocks[v->chosen_space->block_idx], v->chosen_space, rec.space_id);
        rec.vehicule_type = v->vehicule_type;
        rec.user_type = v->user_type;
        rec.user_state = v->user_state;
        rec.flags = extra_flags | (v->fines > 0 ? SESS_FINED : 0) | (v->was_reserved ? SESS_RESERVED : 0);
        rec.in = (long long)(had_stay ? (v->was_reserved ? v->entry_date : v->clock_in_date) : v->search_since);
        rec.out = (long long)v->clock_out_date;
        rec.amount = bill->amount;
        rec.paid_before = bill->prepaid;
        rec.fines = bill->fines;
        park_history_add(pm, &rec);
        if (pm->history_path[0]) storage_append_history(pm->history_path, &rec);
    }
    if (had_stay && v->chosen_space) release_space(pm, v->chosen_space);
    pm->prepaid_live -= v->charged;
    park_log(pm, "%s left - total %.3f TND (due %.3f)", v->matricule, bill->amount, bill->due);

    vehicule key;
    memset(&key, 0, sizeof key);
    snprintf(key.matricule, sizeof key.matricule, "%s", v->matricule);
    tree_delete(pm->registry, &key);       /* frees v */
}

bool park_checkout(ParkingManager *pm, const char *plate, Bill *bill_out) {
    vehicule *v = park_find(pm, plate);
    if (v == NULL) return false;
    Bill b;
    finish_session(pm, v, &b, 0);
    if (bill_out) *bill_out = b;
    return true;
}

/* ====================================================================
 *  Module A - VIP reservations (shedule.md)
 * ==================================================================== */
ResResult park_reserve(ParkingManager *pm, const VehicleInfo *info, space *chosen, vehicule **out) {
    if (out) *out = NULL;
    if (!info_valid(info) || info->user_type != USER_VIP || !info->has_phone) return RES_NOT_VIP;
    vehicule *v = make_vehicle(info, park_now(pm));
    if (v == NULL) return RES_NOMEM;
    if (park_find(pm, v->matricule) != NULL) { free(v); return RES_DUPLICATE; }
    v->was_reserved = true;
    begin_billing(pm, v, v->entry_date);                   /* billing starts at reservation time */
    if (park_assign(pm, v, chosen, STATE_RESERVED) != PL_OK) { free(v); return RES_NO_SPACE; }
    if (!tree_insert(pm->registry, v)) { release_space(pm, v->chosen_space); free(v); return RES_NOMEM; }
    if (!list_push_back(pm->reservations, v)) {
        release_space(pm, v->chosen_space);
        tree_delete(pm->registry, v);          /* frees v */
        return RES_NOMEM;
    }
    char id[SPACE_ID_LEN];
    park_space_id(&pm->blocks[v->chosen_space->block_idx], v->chosen_space, id);
    park_log(pm, "%s reserved %s (billing started)", v->matricule, id);
    if (out) *out = v;
    return RES_OK;
}

bool park_clock_in(ParkingManager *pm, const char *plate) {
    vehicule *v = park_find(pm, plate);
    if (v == NULL || v->state != STATE_RESERVED) return false;
    list_remove_ptr(pm->reservations, v);
    v->state = STATE_PARKED;
    v->clock_in_date = park_now(pm);
    park_log(pm, "%s clocked in (reservation honoured)", v->matricule);
    return true;
}

int park_expire_reservations(ParkingManager *pm) {
    unsigned n = list_size(pm->reservations);
    if (n == 0) return 0;
    vehicule **tmp = malloc(n * sizeof *tmp);
    if (tmp == NULL) return 0;
    for (unsigned i = 0; i < n; i++) tmp[i] = list_get(pm->reservations, i);
    int count = 0;
    time_t now = park_now(pm);
    for (unsigned i = 0; i < n; i++) {
        if (now - tmp[i]->entry_date < (time_t)pm->reserve_timeout_min * 60) continue;
        Bill b;
        park_log(pm, "%s reservation expired (no-show)", tmp[i]->matricule);
        finish_session(pm, tmp[i], &b, SESS_NOSHOW);
        count++;
    }
    free(tmp);
    return count;
}

/* ====================================================================
 *  Statistics
 * ==================================================================== */
typedef struct { ParkStats *st; time_t now; double total_min; } StatCtx;

static void stat_visit(void *data, void *user) {
    const SessionRec *r = data;
    StatCtx *c = user;
    c->st->exits_total++;
    c->st->revenue_total += r->amount;
    if (r->flags & SESS_FINED) c->st->fined_sessions++;
    if (same_day((time_t)r->out, c->now)) c->st->revenue_today += r->amount - r->paid_before;
    c->total_min += (double)(r->out - r->in) / 60.0;
    if (r->vehicule_type >= 0 && r->vehicule_type < VTYPE_TOTAL) c->st->by_type[r->vehicule_type]++;
}

static void state_count(void *data, void *user) {
    const vehicule *v = data;
    ParkStats *st = user;
    if (v->state == STATE_SEARCHING) st->searching++;
    if (v->state == STATE_WRONG_PLACE) st->wrong_place++;
    if (v->state == STATE_SECURITY) st->security++;
}

void park_stats(const ParkingManager *pm, ParkStats *st) {
    memset(st, 0, sizeof *st);
    st->total = park_total_spaces(pm);
    for (int b = 0; b < pm->num_blocks; b++)
        for (int r = 0; r < pm->blocks[b].block_lines; r++)
            for (int c = 0; c < pm->blocks[b].block_cols; c++) {
                const vehicule *v = pm->blocks[b].espace[r][c].voiture;
                if (v == NULL) continue;
                st->occupied++;
                if (v->state == STATE_RESERVED) st->reserved++;
            }
    st->free_total = st->total - st->occupied;
    st->occupancy_pct = st->total ? 100.0 * st->occupied / st->total : 0.0;
    st->vip_queue = (int)queue_size(pm->vip_queue);
    st->visitor_queue = (int)queue_size(pm->visitor_queue);
    tree_foreach_infix(pm->registry, state_count, st);
    StatCtx ctx = { st, park_now(pm), 0.0 };
    list_foreach(pm->history, stat_visit, &ctx);
    st->avg_stay_min = st->exits_total ? ctx.total_min / st->exits_total : 0.0;
    st->revenue_total += pm->prepaid_live;                 /* card charges of vehicles still inside */
    st->vip_subscribers = park_vip_subscriber_count(pm);
    st->vip_subscription_daily_revenue = st->vip_subscribers * pm->vip_monthly_fee / 30.0;
    st->revenue_today += st->vip_subscription_daily_revenue;
    st->revenue_total += st->vip_subscription_daily_revenue;
    st->rollover_total = pm->rollover_total;
}

static time_t local_day_start(time_t value) {
    const struct tm *current = localtime(&value);
    if (!current) return (time_t)-1;
    struct tm day = *current;
    day.tm_hour = 0;
    day.tm_min = 0;
    day.tm_sec = 0;
    day.tm_isdst = -1;
    return mktime(&day);
}

static int compare_days_desc(const void *left, const void *right) {
    time_t a = *(const time_t *)left;
    time_t b = *(const time_t *)right;
    return a < b ? 1 : a > b ? -1 : 0;
}

bool park_history_dates(const ParkingManager *pm, time_t **dates, size_t *count) {
    if (!pm || !dates || !count) return false;
    *dates = NULL;
    *count = 0;

    size_t capacity = list_size(pm->history);
    if (!capacity) return true;
    if (capacity > SIZE_MAX / sizeof **dates) return false;
    time_t *result = malloc(capacity * sizeof *result);
    if (!result) return false;

    size_t length = 0;
    for (unsigned i = 0; i < list_size(pm->history); i++) {
        const SessionRec *rec = list_get(pm->history, i);
        time_t day = local_day_start((time_t)rec->out);
        if (day != (time_t)-1) result[length++] = day;
    }
    qsort(result, length, sizeof *result, compare_days_desc);

    size_t unique = 0;
    for (size_t i = 0; i < length; i++) {
        if (unique == 0 || result[i] != result[unique - 1]) result[unique++] = result[i];
    }
    *dates = result;
    *count = unique;
    return true;
}

typedef struct {
    time_t day;
    ParkDailyStats *stats;
    double total_min;
} DailyStatCtx;

static void daily_stat_visit(void *data, void *user) {
    const SessionRec *rec = data;
    DailyStatCtx *ctx = user;
    if (!same_day((time_t)rec->out, ctx->day)) return;

    ctx->stats->completed_stays++;
    ctx->stats->parking_revenue += rec->amount;
    if (rec->flags & SESS_FINED) ctx->stats->fined_stays++;
    ctx->total_min += (double)(rec->out - rec->in) / 60.0;
    if (rec->vehicule_type >= 0 && rec->vehicule_type < VTYPE_TOTAL)
        ctx->stats->by_type[rec->vehicule_type]++;
}

bool park_stats_for_day(const ParkingManager *pm, time_t day, ParkDailyStats *st) {
    if (!pm || !st || local_day_start(day) == (time_t)-1) return false;
    memset(st, 0, sizeof *st);
    DailyStatCtx ctx = { day, st, 0.0 };
    list_foreach(pm->history, daily_stat_visit, &ctx);
    if (st->completed_stays) st->avg_stay_min = ctx.total_min / st->completed_stays;

    if (same_day(day, park_now(pm))) {
        st->vip_subscribers = park_vip_subscriber_count(pm);
        st->vip_subscription_revenue = st->vip_subscribers * pm->vip_monthly_fee / 30.0;
        st->vip_subscription_revenue_available = true;
    }
    return true;
}

/* ====================================================================
 *  Configuration
 * ==================================================================== */
void park_config_default(ParkConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->blocks[0] = (BlockSpec){ 'A', 4, 6 };
    cfg->blocks[1] = (BlockSpec){ 'B', 4, 6 };
    cfg->num_blocks = 2;
    cfg->n_vip_std = 6;
    cfg->n_vip_acc = 1;
    cfg->n_vis_acc = 2;
    cfg->offset = 2.0;
    cfg->hour_price = 0.5;
    cfg->vip_monthly_fee = 30.0;
    cfg->vip_queue_cap = 10;
    cfg->visitor_queue_cap = 20;
    cfg->lanes = 3;
    cfg->reserve_timeout_min = 30;
    cfg->security_fee = 10.0;
    cfg->wrong_tolerance_min = 5;
}

int park_parse_blocks(const char *spec, BlockSpec *out, int max) {
    char buf[256];
    snprintf(buf, sizeof buf, "%s", spec ? spec : "");
    for (char *p = buf; *p; p++) *p = (char)tolower((unsigned char)*p);
    int n = 0;
    for (char *tok = strtok(buf, ",; \t"); tok; tok = strtok(NULL, ",; \t")) {
        char l;
        int lines, cols;
        if (sscanf(tok, " %c:%dx%d", &l, &lines, &cols) != 3) return -1;
        l = (char)toupper((unsigned char)l);
        if (!isalpha((unsigned char)l) || lines < 1 || cols < 1 || lines > 30 || cols > 30 || n >= max) return -1;
        for (int i = 0; i < n; i++) if (out[i].letter == l) return -1;     /* duplicate letter */
        out[n++] = (BlockSpec){ l, lines, cols };
    }
    return n > 0 ? n : -1;
}

void park_blocks_to_string(const ParkConfig *cfg, char *out, size_t len) {
    size_t used = 0;
    out[0] = '\0';
    for (int i = 0; i < cfg->num_blocks && used + 12 < len; i++)
        used += (size_t)snprintf(out + used, len - used, "%s%c:%dx%d", i ? "," : "",
                                 cfg->blocks[i].letter, cfg->blocks[i].lines, cfg->blocks[i].cols);
}

CfgStatus park_config_validate(const ParkConfig *cfg, char *msg, size_t len) {
    if (msg && len) msg[0] = '\0';
#define FAIL(text) do { if (msg && len) snprintf(msg, len, "%s", text); return CFG_ERR; } while (0)
    if (cfg->num_blocks < 1) FAIL("Define at least one block (e.g. A:4x6).");
    int total = 0;
    for (int i = 0; i < cfg->num_blocks; i++) {
        if (cfg->blocks[i].lines < 1 || cfg->blocks[i].cols < 1) FAIL("A block needs at least 1 line and 1 column.");
        total += cfg->blocks[i].lines * cfg->blocks[i].cols;
    }
    if (cfg->n_vip_std < 0 || cfg->n_vip_acc < 0 || cfg->n_vis_acc < 0) FAIL("Space counts cannot be negative.");
    if (cfg->n_vip_std + cfg->n_vip_acc + cfg->n_vis_acc > total) FAIL("More special spaces than spaces in the grid.");
    if (!isfinite(cfg->offset) || !isfinite(cfg->hour_price) || !isfinite(cfg->security_fee) ||
        !isfinite(cfg->vip_monthly_fee) || cfg->offset < 0 || cfg->hour_price < 0 ||
        cfg->security_fee < 0 || cfg->vip_monthly_fee < 0)
        FAIL("Prices must be finite and cannot be negative.");
    if (cfg->vip_queue_cap < 1 || cfg->visitor_queue_cap < 1) FAIL("Queue capacities must be at least 1.");
    if (cfg->lanes < 2 || cfg->lanes > 3) FAIL("The parking entrance has 2 or 3 lanes.");
    if (cfg->reserve_timeout_min < 1 || cfg->wrong_tolerance_min < 1) FAIL("Timeouts must be at least 1 minute.");
#undef FAIL
    if (cfg->n_vip_acc + cfg->n_vis_acc < MIN_ACCESSIBILITY_SPACES) {
        if (msg && len)
            snprintf(msg, len, "Fewer than %d accessibility spaces: the administration (199) must be informed.",
                     MIN_ACCESSIBILITY_SPACES);
        return CFG_WARN_ACCESS;
    }
    return CFG_OK;
}

/* "A03, B12" -> mark these (still default) spaces. Returns how many were marked. */
static int mark_ids(ParkingManager *pm, const char *list_str, UserType t, UserState s) {
    char buf[IDS_LEN];
    snprintf(buf, sizeof buf, "%s", list_str);
    int n = 0;
    for (char *tok = strtok(buf, ",; \t"); tok; tok = strtok(NULL, ",; \t")) {
        space *sp = park_find_space(pm, tok);
        if (sp == NULL || sp->space_type != USER_NORMAL || sp->space_state != USER_STANDARD) continue;
        sp->space_type = t;
        sp->space_state = s;
        n++;
    }
    return n;
}

/* Explicit ids first; the remaining special spaces are appended at the END of the grid. */
static void layout_spaces(ParkingManager *pm, const ParkConfig *cfg) {
    int av = cfg->n_vip_acc - mark_ids(pm, cfg->acc_vip_ids, USER_VIP, USER_ACCESSIBILITY);
    int as = cfg->n_vis_acc - mark_ids(pm, cfg->acc_vis_ids, USER_NORMAL, USER_ACCESSIBILITY);
    int vs = cfg->n_vip_std - mark_ids(pm, cfg->vip_ids, USER_VIP, USER_STANDARD);
    for (int b = pm->num_blocks - 1; b >= 0 && (av > 0 || as > 0 || vs > 0); b--)
        for (int r = pm->blocks[b].block_lines - 1; r >= 0; r--)
            for (int c = pm->blocks[b].block_cols - 1; c >= 0; c--) {
                space *sp = &pm->blocks[b].espace[r][c];
                if (sp->space_type != USER_NORMAL || sp->space_state != USER_STANDARD) continue;
                if (av > 0)      { sp->space_type = USER_VIP;    sp->space_state = USER_ACCESSIBILITY; av--; }
                else if (as > 0) { sp->space_type = USER_NORMAL; sp->space_state = USER_ACCESSIBILITY; as--; }
                else if (vs > 0) { sp->space_type = USER_VIP;    sp->space_state = USER_STANDARD;      vs--; }
                else return;
            }
}

void park_apply_pricing(ParkingManager *pm, const ParkConfig *cfg) {
    park_set_prices(pm, cfg->offset, cfg->hour_price);
    pm->vip_monthly_fee = cfg->vip_monthly_fee;
    pm->vip_queue_cap = cfg->vip_queue_cap;
    pm->visitor_queue_cap = cfg->visitor_queue_cap;
    pm->reserve_timeout_min = cfg->reserve_timeout_min;
    pm->security_fee = cfg->security_fee;
    pm->wrong_tolerance_min = cfg->wrong_tolerance_min;
    pm->lanes = cfg->lanes;
    pm->bypass_lane = true;     /* 3 lanes: middle lane, 2 lanes: the second lane */
}

/* ====================================================================
 *  Life cycle
 * ==================================================================== */
void park_history_add(ParkingManager *pm, const SessionRec *rec) {
    SessionRec *copy = malloc(sizeof *copy);
    if (copy == NULL) return;
    *copy = *rec;
    if (!list_push_back(pm->history, copy)) free(copy);
}

void park_set_history_file(ParkingManager *pm, const char *path) {
    snprintf(pm->history_path, sizeof pm->history_path, "%s", path ? path : "");
}

void park_set_subscriptions_file(ParkingManager *pm, const char *path) {
    snprintf(pm->subscriptions_path, sizeof pm->subscriptions_path, "%s", path ? path : "");
}

static VipSubscription *find_subscription(const ParkingManager *pm, const char *user_id) {
    if (!pm || !user_id || !*user_id) return NULL;
    for (unsigned i = 0; i < list_size(pm->vip_subscriptions); i++) {
        VipSubscription *sub = list_get(pm->vip_subscriptions, i);
        if (!strcmp(sub->user_id, user_id)) return sub;
    }
    return NULL;
}

bool park_vip_is_active(const ParkingManager *pm, const char *user_id) {
    return find_subscription(pm, user_id) != NULL;
}

int park_vip_subscriber_count(const ParkingManager *pm) {
    return pm ? (int)list_size(pm->vip_subscriptions) : 0;
}

bool park_vip_subscribe(ParkingManager *pm, const char *user_id, const char *plate) {
    if (!pm || !user_id || !plate || !*user_id || !*plate ||
        strlen(user_id) >= ID_LEN || strlen(plate) >= PLATE_LEN ||
        strpbrk(user_id, "\t\r\n") || strpbrk(plate, "\t\r\n")) return false;
    VipSubscription *existing = find_subscription(pm, user_id);
    if (existing) {
        snprintf(existing->matricule, sizeof existing->matricule, "%s", plate);
        return true;
    }
    VipSubscription *sub = calloc(1, sizeof *sub);
    if (!sub) return false;
    snprintf(sub->user_id, sizeof sub->user_id, "%s", user_id);
    snprintf(sub->matricule, sizeof sub->matricule, "%s", plate);
    if (!list_push_back(pm->vip_subscriptions, sub)) {
        free(sub);
        return false;
    }
    return true;
}

bool park_vip_cancel(ParkingManager *pm, const char *user_id) {
    VipSubscription *sub = find_subscription(pm, user_id);
    if (!sub || !list_remove_ptr(pm->vip_subscriptions, sub)) return false;
    free(sub);
    return true;
}

ParkingManager *park_new(const ParkConfig *cfg) {
    char msg[128];
    if (cfg == NULL || park_config_validate(cfg, msg, sizeof msg) == CFG_ERR) return NULL;
    ParkingManager *pm = calloc(1, sizeof *pm);
    if (pm == NULL) return NULL;
    vtype_init();

    pm->blocks = calloc((size_t)cfg->num_blocks, sizeof(block));
    pm->vip_queue = queue_new();
    pm->visitor_queue = queue_new();
    pm->registry = tree_new(vehicle_cmp);
    pm->reservations = list_new();
    pm->history = list_new();
    pm->vip_subscriptions = list_new();
    pm->journal = stack_new();
    if (!pm->blocks || !pm->vip_queue || !pm->visitor_queue || !pm->registry ||
        !pm->reservations || !pm->history || !pm->vip_subscriptions || !pm->journal) { park_free(pm); return NULL; }

    for (int i = 0; i < cfg->num_blocks; i++) {
        pm->blocks[i] = create_block(cfg->blocks[i].letter, cfg->blocks[i].lines, cfg->blocks[i].cols);
        pm->num_blocks = i + 1;
        if (pm->blocks[i].espace == NULL) { park_free(pm); return NULL; }
        for (int r = 0; r < pm->blocks[i].block_lines; r++)
            for (int c = 0; c < pm->blocks[i].block_cols; c++) pm->blocks[i].espace[r][c].block_idx = i;
    }
    pm->offset = cfg->offset;
    pm->hour_price = cfg->hour_price;
    pm->vip_monthly_fee = cfg->vip_monthly_fee;
    park_apply_pricing(pm, cfg);
    pm->day_start = midnight_after(time(NULL));
    layout_spaces(pm, cfg);
    park_recount(pm);

    int acc = 0;
    for (int b = 0; b < pm->num_blocks; b++)
        for (int r = 0; r < pm->blocks[b].block_lines; r++)
            for (int c = 0; c < pm->blocks[b].block_cols; c++)
                if (pm->blocks[b].espace[r][c].space_state == USER_ACCESSIBILITY) acc++;
    pm->access_alert = acc < MIN_ACCESSIBILITY_SPACES;
    park_log(pm, "Parking ready: %d spaces%s", park_total_spaces(pm),
             pm->access_alert ? " - ALERT: fewer than 2 accessibility spaces, inform administration (199)" : "");
    return pm;
}

void park_free(ParkingManager *pm) {
    if (pm == NULL) return;
    /* queue_free/list_free/tree_free free the stored data: the vehicles are owned by the
     * registry only, so detach them from the queues and the reservation list first. */
    if (pm->vip_queue) while (queue_dequeue(pm->vip_queue) != NULL) { }
    if (pm->visitor_queue) while (queue_dequeue(pm->visitor_queue) != NULL) { }
    if (pm->reservations) while (list_pop_front(pm->reservations) != NULL) { }
    queue_free(pm->vip_queue);
    queue_free(pm->visitor_queue);
    list_free(pm->reservations);
    tree_free(pm->registry);
    list_free(pm->history);
    list_free(pm->vip_subscriptions);
    stack_free(pm->journal);
    for (int i = 0; i < pm->num_blocks; i++) free_block(&pm->blocks[i]);
    free(pm->blocks);
    free(pm);
}
