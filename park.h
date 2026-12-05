#ifndef PROJET_C_PARK_H
#define PROJET_C_PARK_H

/*
 * Smart Parking - business logic (NO GTK in here, so it can be unit-tested).
 *
 * Data structures used (course chapters):
 *   struct / typedef / enum   -> Ch.3      dynamic 2D matrix of spaces -> Ch.4
 *   linked-list queues        -> Ch.6      stack (journal)             -> Ch.6
 *   binary search tree        -> Ch.8      (vehicle registry keyed by plate)
 *   binary files / text files -> Ch.7      (storage.c)
 */

#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include "queue.h"
#include "list.h"
#include "stack.h"
#include "tree.h"
#include "vtype.h"

#define ID_LEN        16
#define PLATE_LEN     16
#define CARD_LEN      24
#define SPACE_ID_LEN  12
#define MAX_BLOCKS    26
#define IDS_LEN       256
#define MIN_ACCESSIBILITY_SPACES 2

/* ---------------------------------------------------------------- enums */
typedef enum { USER_NORMAL, USER_VIP } UserType;                  /* visitor / VIP  (also used for spaces) */
typedef enum { USER_ACCESSIBILITY, USER_STANDARD } UserState;     /* accessibility / standard (also spaces) */
typedef enum {
    STATE_NONE,
    STATE_QUEUED,        /* waiting in the VIP / visitor queue                      */
    STATE_SEARCHING,     /* admitted, driving around looking for a place (phone users) */
    STATE_WRONG_PLACE,   /* standing on a place it is not allowed to use (timer running) */
    STATE_SECURITY,      /* security was sent: must be guided to a place or leave   */
    STATE_RESERVED,      /* VIP reservation, billing already running                */
    STATE_PARKED
} VehicleState;
typedef enum { PAY_CASH, PAY_CARD } PayMethod;

/* ------------------------------------------------------------ structures */
struct space; /* forward declaration (vehicle <-> space are mutually linked) */

typedef struct vehicule {
    char user_id[ID_LEN];
    char matricule[PLATE_LEN];         /* normalised: upper case, no blanks */
    UserState user_state;
    UserType user_type;
    int vehicule_type;                 /* leaf id of the vtype binary tree */
    PayMethod pay;
    char card_id[CARD_LEN];
    bool has_phone;
    bool accepts_terms;                /* accessibility user accepts a standard space */
    bool was_reserved;                 /* billing starts at reservation time */
    bool downgraded;                   /* VIP without phone -> treated as visitor */
    VehicleState state;
    time_t entry_date;                 /* sign-in / reservation time */
    time_t clock_in_date;              /* time the vehicle got its space */
    time_t clock_out_date;
    char chosen_block_letter;
    struct space *chosen_space;        /* valid place, or the wrong one while STATE_WRONG_PLACE */
    /* get_added_to_the_place.md */
    time_t search_since;               /* admission time: the tolerance timer starts here */
    int wrong_attempts;                /* consecutive wrong places (3 -> security) */
    double fines;                      /* security intervention fees, paid at the end */
    /* staying.md: billing by day segments */
    time_t seg_start;                  /* start of the current day segment */
    double seg_price;                  /* hour price in force for this segment */
    double carry;                      /* usage of the closed segments (TND, exact) */
    double offset_fee;                 /* fixed fee taken when billing started */
    double charged;                    /* already taken from the credit card at daily rollovers */
    bool offset_charged;
} vehicule;

typedef struct space {
    UserState space_state;             /* USER_ACCESSIBILITY or USER_STANDARD */
    UserType space_type;               /* USER_VIP or USER_NORMAL (current type) */
    int row, col;
    int block_idx;                     /* index in ParkingManager.blocks */
    bool borrowed;                     /* visitor space temporarily lent to a VIP */
    vehicule *voiture;                 /* NULL = free */
} space;

typedef struct block {
    char block_letter;
    int block_lines;
    int block_cols;
    space **espace;                    /* dynamic 2D matrix [lines][cols] */
} block;

/* ------------------------------------------------------- configuration */
typedef struct { char letter; int lines, cols; } BlockSpec;

typedef struct ParkConfig {
    BlockSpec blocks[MAX_BLOCKS];
    int num_blocks;
    int n_vip_std;                     /* VIP standard spaces            */
    int n_vip_acc;                     /* VIP accessibility spaces       */
    int n_vis_acc;                     /* visitor accessibility spaces   */
    char vip_ids[IDS_LEN];             /* optional explicit ids "A01,B03" */
    char acc_vip_ids[IDS_LEN];
    char acc_vis_ids[IDS_LEN];
    double offset;                     /* fixed fee charged at the start (TND)  */
    double hour_price;                 /* price of one hour (TND)               */
    double vip_monthly_fee;             /* VIP subscription price (TND / month)  */
    int vip_queue_cap, visitor_queue_cap;
    int lanes;                         /* 2 or 3 entry lanes                     */
    int reserve_timeout_min;           /* reservation expires after n minutes    */
    double security_fee;               /* security intervention fee (TND, default 10) */
    int wrong_tolerance_min;           /* tolerance before security is sent (default 5) */
    bool web_lan;                      /* web server reachable from the local network (phones) */
} ParkConfig;

typedef enum { CFG_OK, CFG_WARN_ACCESS, CFG_ERR } CfgStatus;

void park_config_default(ParkConfig *cfg);
CfgStatus park_config_validate(const ParkConfig *cfg, char *msg, size_t msg_len);
int park_parse_blocks(const char *spec, BlockSpec *out, int max);   /* "A:4x6,B:3x5" -> n or -1 */
void park_blocks_to_string(const ParkConfig *cfg, char *out, size_t len);

/* ------------------------------------------------------------- records */
typedef struct SessionRec {            /* one finished stay (binary file record) */
    char user_id[ID_LEN];
    char matricule[PLATE_LEN];
    char space_id[SPACE_ID_LEN];
    int vehicule_type, user_type, user_state;
    int flags;                         /* SESS_* bit mask */
    long long in, out;
    double amount;                     /* total bill of the stay             */
    double paid_before;                /* part already charged at daily rollovers */
    double fines;                      /* security fees included in amount   */
} SessionRec;
enum { SESS_FINED = 1, SESS_RESERVED = 2, SESS_NOSHOW = 4 };

typedef struct JournalEntry { time_t t; char msg[120]; } JournalEntry;

typedef struct Bill {
    double offset;                     /* fixed fee                                */
    double usage;                      /* max(h, h*d) summed over the day segments */
    double fines;                      /* security fees                            */
    double amount;                     /* offset + usage + fines                   */
    double prepaid;                    /* already charged to the card at rollovers */
    double due;                        /* amount - prepaid                         */
    long seconds;
    int hours;                         /* started hours, display only              */
} Bill;

typedef struct ParkStats {
    int total, free_total, occupied, reserved;
    int searching, wrong_place, security;
    int vip_queue, visitor_queue;
    double occupancy_pct;
    int exits_total;
    double revenue_total, revenue_today, avg_stay_min;
    int vip_subscribers;
    double vip_subscription_daily_revenue;
    double rollover_total;             /* card charges taken at daily rollovers */
    int fined_sessions;
    int by_type[VTYPE_TOTAL];          /* stays per current or legacy vehicle type id */
} ParkStats;

typedef struct ParkDailyStats {
    int completed_stays;
    int fined_stays;
    double parking_revenue;
    double avg_stay_min;
    int vip_subscribers;
    double vip_subscription_revenue;
    bool vip_subscription_revenue_available;
    int by_type[VTYPE_TOTAL];
} ParkDailyStats;

/* --------------------------------------------------------- the manager */
typedef struct ParkingManager {
    /* O(1) counters of FREE spaces by category */
    int fvs;   /* free VIP standard          */
    int favs;  /* free VIP accessibility     */
    int fes;   /* free visitor standard      */
    int faes;  /* free visitor accessibility */

    int num_blocks;
    block *blocks;

    queue *vip_queue;                  /* served first            */
    queue *visitor_queue;              /* served when VIP is empty */
    int vip_queue_cap, visitor_queue_cap;
    bool bypass_lane;                  /* middle lane: let a serviceable vehicle pass a blocked head */
    int lanes;

    tree *registry;                    /* BST of every vehicle currently in the system, key = plate */
    list *reservations;                /* VIP reservations waiting for clock-in (module A) */
    list *history;                     /* SessionRec* of finished stays */
    list *vip_subscriptions;           /* VipSubscription* keyed by user id */
    stack *journal;                    /* JournalEntry* (newest on top)  (module C) */

    double offset, hour_price, vip_monthly_fee;
    double security_fee;
    int reserve_timeout_min, wrong_tolerance_min;
    time_t day_start;                  /* midnight of the current billing day */
    double prepaid_live;               /* card charges of vehicles still inside */
    double rollover_total;
    long time_shift;                   /* simulated clock (seconds added to time()) */
    bool access_alert;                 /* fewer than 2 accessibility spaces -> call 199 */
    char history_path[512];            /* "" = do not persist */
    char subscriptions_path[512];
} ParkingManager;

typedef struct VipSubscription {
    char user_id[ID_LEN];
    char matricule[PLATE_LEN];
} VipSubscription;

/* ------------------------------------------------------------ results */
typedef struct VehicleInfo {
    char user_id[ID_LEN], matricule[PLATE_LEN], card_id[CARD_LEN];
    int vehicule_type;
    UserType user_type;
    UserState user_state;
    bool has_phone, accepts_terms;
    PayMethod pay;
} VehicleInfo;

typedef enum { ENQ_OK, ENQ_FULL, ENQ_DUPLICATE, ENQ_INVALID, ENQ_UNSERVICEABLE, ENQ_NOMEM } EnqResult;
typedef enum { PL_OK, PL_NONE, PL_OCCUPIED, PL_FORBIDDEN } PlaceResult;
typedef enum { DQ_EMPTY, DQ_OK, DQ_OK_BYPASS, DQ_BLOCKED, DQ_BAD_TARGET } DequeueResult;
typedef enum { RES_OK, RES_NOT_VIP, RES_DUPLICATE, RES_NO_SPACE, RES_NOMEM } ResResult;
typedef enum { TP_OK, TP_WRONG, TP_SECURITY, TP_OCCUPIED, TP_NO_SUCH_SPACE, TP_BAD_STATE } TakeResult;

/* -------------------------------------------------------------- API */
ParkingManager *park_new(const ParkConfig *cfg);
void park_free(ParkingManager *pm);
void park_apply_pricing(ParkingManager *pm, const ParkConfig *cfg);   /* live-editable settings */
void park_set_prices(ParkingManager *pm, double offset, double hour_price);   /* splits the billing segments */
void park_set_history_file(ParkingManager *pm, const char *path);
void park_set_subscriptions_file(ParkingManager *pm, const char *path);
void park_history_add(ParkingManager *pm, const SessionRec *rec);     /* also used when loading */
bool park_vip_is_active(const ParkingManager *pm, const char *user_id);
int park_vip_subscriber_count(const ParkingManager *pm);
bool park_vip_subscribe(ParkingManager *pm, const char *user_id, const char *plate);
bool park_vip_cancel(ParkingManager *pm, const char *user_id);

time_t park_now(const ParkingManager *pm);
void park_advance_time(ParkingManager *pm, long seconds);             /* demo / tests */
void park_recount(ParkingManager *pm);
int park_total_spaces(const ParkingManager *pm);
int park_vehicles_inside(const ParkingManager *pm);

space *park_find_space(const ParkingManager *pm, const char *id);     /* "A03" */
void park_space_id(const block *b, const space *sp, char out[SPACE_ID_LEN]);
vehicule *park_find(const ParkingManager *pm, const char *plate);

/* sign-in (phone or check-in station) -> queue */
EnqResult park_check_in(ParkingManager *pm, const VehicleInfo *info, vehicule **out);
/* hand-over from queue to space; target==NULL -> automatic best space */
DequeueResult park_dequeue_next(ParkingManager *pm, space *target, vehicule **out);
PlaceResult park_assign(ParkingManager *pm, vehicule *v, space *target, VehicleState st);
bool park_can_use(const vehicule *v, const space *sp);                /* rule check only */
/* get_added_to_the_place.md: a phone user chooses his place on the grid. Wrong places are warned;
 * 3 wrong choices in a row, or the tolerance timer, send security (fee). */
TakeResult park_take_place(ParkingManager *pm, const char *plate, const char *space_id, char *why, size_t why_len);
/* Operator / security guidance: place a SEARCHING / WRONG / SECURITY vehicle (target NULL = best place). */
PlaceResult park_guide(ParkingManager *pm, const char *plate, space *target);
long park_tolerance_left(const ParkingManager *pm, const vehicule *v);   /* seconds, may be <= 0 */
int park_queue_position(const ParkingManager *pm, const vehicule *v);    /* 1-based, 0 = not queued */
typedef void (*vehicle_fn)(vehicule *v, void *user_data);
void park_foreach_vehicle(const ParkingManager *pm, vehicle_fn fn, void *user_data);   /* plate order */
/* once per second: daily rollover billing, reservation expiry, tolerance timers */
void park_tick(ParkingManager *pm);
/* module A: VIP reservations */
ResResult park_reserve(ParkingManager *pm, const VehicleInfo *info, space *chosen, vehicule **out);
bool park_clock_in(ParkingManager *pm, const char *plate);
int park_expire_reservations(ParkingManager *pm);
/* exit + billing */
Bill park_estimate(const ParkingManager *pm, const vehicule *v);
bool park_checkout(ParkingManager *pm, const char *plate, Bill *bill_out);
/* statistics + module C: journal */
void park_stats(const ParkingManager *pm, ParkStats *st);
/* Returns local dates represented by completed history records, newest first. Caller frees. */
bool park_history_dates(const ParkingManager *pm, time_t **dates, size_t *count);
bool park_stats_for_day(const ParkingManager *pm, time_t day, ParkDailyStats *st);
void park_log(ParkingManager *pm, const char *fmt, ...);
typedef void (*journal_fn)(const JournalEntry *e, void *user_data);
void park_journal_foreach(ParkingManager *pm, int max, journal_fn fn, void *user_data); /* newest first */

/* blocks (Ch.4) */
block create_block(char letter, int lines, int cols);
void free_block(block *b);

#endif /* PROJET_C_PARK_H */
