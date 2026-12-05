/* Console tests for the parking rules (no GTK). Build: cmake --build . --target park_test */
#include "../park.h"
#include "../storage.h"
#include "../vtype.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define NEAR(a, b) (fabs((a) - (b)) < 1e-6)

static VehicleInfo info(const char *id, const char *plate, UserType t, UserState s, bool phone, bool terms) {
    VehicleInfo i;
    memset(&i, 0, sizeof i);
    snprintf(i.user_id, sizeof i.user_id, "%s", id);
    snprintf(i.matricule, sizeof i.matricule, "%s", plate);
    i.user_type = t; i.user_state = s; i.has_phone = phone; i.accepts_terms = terms;
    i.vehicule_type = 2;
    return i;
}
static VehicleInfo card(VehicleInfo i) { i.pay = PAY_CARD; snprintf(i.card_id, sizeof i.card_id, "CARD-1"); return i; }

static void cnt(const JournalEntry *e, void *u) { (void)e; (*(int *)u)++; }

static int counters_ok(ParkingManager *pm) {
    int a = pm->fvs, b = pm->favs, c = pm->fes, d = pm->faes;
    park_recount(pm);
    return a == pm->fvs && b == pm->favs && c == pm->fes && d == pm->faes;
}
static int free_borrowed(ParkingManager *pm) {
    int n = 0;
    for (int b = 0; b < pm->num_blocks; b++)
        for (int r = 0; r < pm->blocks[b].block_lines; r++)
            for (int c = 0; c < pm->blocks[b].block_cols; c++) {
                space *s = &pm->blocks[b].espace[r][c];
                if (s->borrowed && !s->voiture) n++;
            }
    return n;
}
static time_t local_time(int year, int month, int day, int hour, int minute) {
    struct tm value = { 0 };
    value.tm_year = year - 1900;
    value.tm_mon = month - 1;
    value.tm_mday = day;
    value.tm_hour = hour;
    value.tm_min = minute;
    value.tm_isdst = -1;
    return mktime(&value);
}
static ParkingManager *make(int lines, int cols, int vs, int va, int ha) {
    ParkConfig cfg;
    park_config_default(&cfg);
    cfg.blocks[0] = (BlockSpec){ 'A', lines, cols };
    cfg.num_blocks = 1;
    cfg.n_vip_std = vs; cfg.n_vip_acc = va; cfg.n_vis_acc = ha;
    return park_new(&cfg);
}

int main(void) {
    char msg[128], why[96];
    Bill bill;
    vehicule *v, *got;

    /* ---------------------------------------------------------- vehicle taxonomy + indexed BST */
    vtype_init();
    CHECK(vtype_count() == VTYPE_ACTIVE_COUNT && vtype_height() == 6 &&
          vtype_root()->val == 15 && bst_size(vtype_root()) == 39);
    CHECK(!strcmp(vtype_name(0), "E-bike") && !strcmp(vtype_name(19), "Van / mini van (fuel)") &&
          !strcmp(vtype_name(VTYPE_LEGACY_START + 7), "Minivan") && !strcmp(vtype_name(99), "Unknown"));
    CHECK(bst_find(vtype_root(), 0) && bst_find(vtype_root(), 38) && !bst_find(vtype_root(), 39));
    char *types_json = vtype_json();
    CHECK(types_json && strstr(types_json, "\"name\":\"2-wheeled\"") &&
          strstr(types_json, "\"name\":\"heavy_cars (>4 seats)\""));
    CHECK(types_json && strstr(types_json, "\"name\":\"cycles\",\"children\":[{\"id\":-1,\"name\":\"electric\"") &&
          strstr(types_json, "\"name\":\"e_cars\",\"children\":[{\"id\":-1,\"name\":\"hybrid\""));
    CHECK(types_json && strstr(types_json, "\"name\":\"fuel_cars\",\"children\":[{\"id\":8,\"name\":\"compact\",\"children\":[]},{\"id\":9,\"name\":\"SUV\",\"children\":[]}]") &&
          strstr(types_json, "\"name\":\"fuel_heavy\",\"children\":[{\"id\":18,\"name\":\">=6 seats\",\"children\":[]},{\"id\":19,\"name\":\"van (or mini van)\",\"children\":[]}]"));
    for (int id = VTYPE_ACTIVE_START; id < VTYPE_MAX; id++) {
        char leaf[64];
        snprintf(leaf, sizeof leaf, "\"id\":%d,\"name\":", id);
        CHECK(types_json && strstr(types_json, leaf));
    }
    free(types_json);

    /* ---------------------------------------------------------- layout + counters */
    ParkingManager *pm = make(2, 4, 2, 1, 1);               /* A01-A04 visitor, A05-06 VIP, A07 visitor acc, A08 VIP acc */
    CHECK(pm && park_total_spaces(pm) == 8);
    CHECK(pm->fvs == 2 && pm->favs == 1 && pm->faes == 1 && pm->fes == 4 && !pm->access_alert);
    CHECK(park_find_space(pm, "A08")->space_type == USER_VIP && park_find_space(pm, "A07")->space_state == USER_ACCESSIBILITY);
    CHECK(pm->security_fee == 10.0 && pm->wrong_tolerance_min == 5);

    VehicleInfo arabic_plate = info("arabic", "123تونس4567", USER_NORMAL, USER_STANDARD, false, false);
    arabic_plate.vehicule_type = VTYPE_ACTIVE_START;
    CHECK(strlen(arabic_plate.matricule) == PLATE_LEN - 1);
    CHECK(park_check_in(pm, &arabic_plate, &v) == ENQ_OK);
    CHECK(!strcmp(v->matricule, "123تونس4567") && park_find(pm, "123تونس4567") == v);
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_OK && got == v);
    CHECK(park_checkout(pm, "123تونس4567", NULL));

    /* ---------------------------------------------------------- sign-in rules */
    VehicleInfo i1 = info("u1", "123 tn 1", USER_VIP, USER_STANDARD, false, false);
    CHECK(park_check_in(pm, &i1, &v) == ENQ_OK && v->user_type == USER_NORMAL && v->downgraded);
    CHECK(park_check_in(pm, &i1, NULL) == ENQ_DUPLICATE && park_find(pm, "123TN1") == v);
    VehicleInfo bad = i1; bad.vehicule_type = 99;
    CHECK(park_check_in(pm, &bad, NULL) == ENQ_INVALID);
    CHECK(park_queue_position(pm, v) == 1);

    /* VIP first; phone users enter and SEARCH, phoneless are placed by the algorithm */
    VehicleInfo ip = info("p1", "VIP-1", USER_VIP, USER_STANDARD, true, false);
    CHECK(park_check_in(pm, &ip, &v) == ENQ_OK && park_queue_position(pm, park_find(pm, "123TN1")) == 2);
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_OK && got == v && v->state == STATE_SEARCHING);
    CHECK(pm->fvs == 2 && counters_ok(pm));                   /* nothing taken yet */
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_OK && got->state == STATE_PARKED && !got->has_phone);
    CHECK(counters_ok(pm));
    park_checkout(pm, "123TN1", NULL);

    /* take_a_place.md: VIP on a VIP space converts a visitor space (fes--, fvs net unchanged) */
    CHECK(park_take_place(pm, "vip-1", "A05", why, sizeof why) == TP_OK);
    CHECK(pm->fvs == 2 && pm->fes == 3 && free_borrowed(pm) == 1 && counters_ok(pm));
    CHECK(park_checkout(pm, "VIP-1", &bill) && pm->fvs == 2 && pm->fes == 4 && free_borrowed(pm) == 0 && counters_ok(pm));
    /* VIP on a visitor space: that space becomes VIP while he is there, then goes back */
    VehicleInfo ip2 = info("p2", "VIP-2", USER_VIP, USER_STANDARD, true, false);
    park_check_in(pm, &ip2, NULL);
    park_dequeue_next(pm, NULL, NULL);
    space *s1 = park_find_space(pm, "A01");
    CHECK(park_take_place(pm, "VIP-2", "A01", why, sizeof why) == TP_OK && s1->space_type == USER_VIP && s1->borrowed);
    CHECK(pm->fes == 3 && pm->fvs == 2 && counters_ok(pm));
    park_checkout(pm, "VIP-2", NULL);
    CHECK(s1->space_type == USER_NORMAL && pm->fes == 4 && counters_ok(pm));

    /* ---------------------------------------------------------- wrong place -> warnings -> security */
    VehicleInfo iw = info("w1", "WRONG-1", USER_NORMAL, USER_STANDARD, true, false);
    park_check_in(pm, &iw, NULL);
    park_dequeue_next(pm, NULL, &got);
    CHECK(got->state == STATE_SEARCHING && park_tolerance_left(pm, got) > 290);
    CHECK(park_take_place(pm, "WRONG-1", "A05", why, sizeof why) == TP_WRONG && strstr(why, "VIP"));
    CHECK(got->state == STATE_WRONG_PLACE && got->chosen_space == park_find_space(pm, "A05") && counters_ok(pm));
    CHECK(park_take_place(pm, "WRONG-1", "A07", why, sizeof why) == TP_WRONG && strstr(why, "accessibility"));
    CHECK(park_find_space(pm, "A05")->voiture == NULL && counters_ok(pm));          /* left the first wrong place */
    CHECK(park_take_place(pm, "WRONG-1", "A06", why, sizeof why) == TP_SECURITY);
    CHECK(got->state == STATE_SECURITY && got->fines == 10.0 && got->chosen_space == NULL && counters_ok(pm));
    CHECK(park_take_place(pm, "WRONG-1", "A02", why, sizeof why) == TP_BAD_STATE);
    CHECK(park_guide(pm, "WRONG-1", NULL) == PL_OK && got->state == STATE_PARKED);   /* park with guidance */
    CHECK(park_checkout(pm, "WRONG-1", &bill));
    CHECK(NEAR(bill.fines, 10.0) && NEAR(bill.amount, pm->offset + pm->hour_price + 10.0));

    /* a wrong place corrected in time costs nothing; occupied place is not a "wrong" attempt */
    VehicleInfo ic = info("w2", "CORR-1", USER_NORMAL, USER_STANDARD, true, false);
    VehicleInfo ib = info("w3", "BLOCK-1", USER_NORMAL, USER_STANDARD, false, false);
    park_check_in(pm, &ic, NULL); park_dequeue_next(pm, NULL, &got); vehicule *corr = got;
    park_check_in(pm, &ib, NULL); park_dequeue_next(pm, NULL, &got);               /* phoneless: placed automatically */
    CHECK(got->state == STATE_PARKED);
    CHECK(park_take_place(pm, "CORR-1", "A05", why, sizeof why) == TP_WRONG);
    CHECK(park_take_place(pm, "CORR-1", "A02", why, sizeof why) == TP_OK || park_take_place(pm, "CORR-1", "A03", why, sizeof why) == TP_OK);
    CHECK(corr->state == STATE_PARKED && corr->fines == 0.0 && counters_ok(pm));
    CHECK(park_take_place(pm, "CORR-1", "A04", why, sizeof why) == TP_BAD_STATE);
    park_checkout(pm, "CORR-1", NULL);
    park_checkout(pm, "BLOCK-1", NULL);

    /* tolerance timer (5 min) sends security; leaving only costs the fee */
    VehicleInfo it = info("t1", "SLOW-1", USER_NORMAL, USER_STANDARD, true, false);
    park_check_in(pm, &it, NULL); park_dequeue_next(pm, NULL, &got);
    park_advance_time(pm, 4 * 60);  park_tick(pm);
    CHECK(got->state == STATE_SEARCHING);
    park_advance_time(pm, 2 * 60);  park_tick(pm);
    CHECK(got->state == STATE_SECURITY && got->fines == 10.0);
    int sessions_before = (int)list_size(pm->history);
    CHECK(park_checkout(pm, "SLOW-1", &bill) && NEAR(bill.amount, 10.0) && NEAR(bill.usage, 0.0));
    CHECK((int)list_size(pm->history) == sessions_before + 1 && counters_ok(pm));
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_EMPTY);
    park_free(pm);

    /* ---------------------------------------------------------- queue discipline + middle lane + T&C */
    pm = make(1, 4, 0, 0, 2);                               /* 2 visitor std, 2 visitor accessibility */
    VehicleInfo a1 = info("a1", "ACC-1", USER_NORMAL, USER_ACCESSIBILITY, false, false);
    VehicleInfo a2 = info("a2", "ACC-2", USER_NORMAL, USER_ACCESSIBILITY, false, false);
    VehicleInfo a3 = info("a3", "ACC-3", USER_NORMAL, USER_ACCESSIBILITY, false, false);
    VehicleInfo s1i = info("s1", "STD-1", USER_NORMAL, USER_STANDARD, false, false);
    park_check_in(pm, &a1, NULL); park_check_in(pm, &a2, NULL);
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_OK && got->chosen_space->space_state == USER_ACCESSIBILITY);
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_OK && pm->faes == 0);
    park_check_in(pm, &a3, NULL); park_check_in(pm, &s1i, NULL);
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_OK_BYPASS && !strcmp(got->matricule, "STD-1"));   /* middle lane */
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_BLOCKED);                                          /* ACC-3 waits */
    park_find(pm, "ACC-3")->accepts_terms = true;                                                    /* accepts T&C */
    CHECK(park_dequeue_next(pm, NULL, &got) == DQ_OK && got->chosen_space->space_state == USER_STANDARD);
    CHECK(counters_ok(pm));
    pm->visitor_queue_cap = 1;
    VehicleInfo q1 = info("q1", "Q-1", USER_NORMAL, USER_STANDARD, false, false);
    VehicleInfo q2 = info("q2", "Q-2", USER_NORMAL, USER_STANDARD, false, false);
    CHECK(park_check_in(pm, &q1, NULL) == ENQ_OK && park_check_in(pm, &q2, NULL) == ENQ_FULL);
    CHECK(park_checkout(pm, "Q-1", &bill) && NEAR(bill.amount, 0.0));
    park_free(pm);

    /* nobody could ever serve an accessibility visitor without T&C when there are no accessibility places */
    pm = make(1, 4, 0, 0, 0);
    CHECK(pm->access_alert);
    VehicleInfo u1 = info("x", "NOACC-1", USER_NORMAL, USER_ACCESSIBILITY, true, false);
    CHECK(park_check_in(pm, &u1, NULL) == ENQ_UNSERVICEABLE);
    u1.accepts_terms = true;
    CHECK(park_check_in(pm, &u1, NULL) == ENQ_OK);
    park_free(pm);

    /* ---------------------------------------------------------- billing: max(h, h*d) */
    pm = make(1, 6, 1, 1, 1);
    VehicleInfo b1 = info("b1", "BILL-1", USER_NORMAL, USER_STANDARD, false, false);
    park_check_in(pm, &b1, NULL); park_dequeue_next(pm, NULL, NULL);
    park_advance_time(pm, 10 * 60);
    bill = park_estimate(pm, park_find(pm, "BILL-1"));
    CHECK(NEAR(bill.usage, 0.5) && NEAR(bill.amount, 2.5));                       /* minimum = one hour */
    park_advance_time(pm, 80 * 60);                                              /* 90 min in total */
    bill = park_estimate(pm, park_find(pm, "BILL-1"));
    CHECK(NEAR(bill.usage, 0.75) && NEAR(bill.amount, 2.75) && bill.hours == 2);  /* proportional, not rounded up */
    park_set_prices(pm, 2.0, 1.0);                                               /* the price changes: segments */
    park_advance_time(pm, 60 * 60);
    bill = park_estimate(pm, park_find(pm, "BILL-1"));
    CHECK(NEAR(bill.usage, 0.75 + 1.0) && NEAR(bill.amount, 2.0 + 1.75));
    park_checkout(pm, "BILL-1", NULL);

    /* daily rollover: the card pays each closed day, cash customers pay everything at the exit */
    pm->hour_price = 0.5;
    VehicleInfo c1 = card(info("c1", "CARD-1", USER_NORMAL, USER_STANDARD, false, false));
    VehicleInfo c2 = info("c2", "CASH-1", USER_NORMAL, USER_STANDARD, false, false);
    park_check_in(pm, &c1, NULL); park_check_in(pm, &c2, NULL);
    park_dequeue_next(pm, NULL, NULL); park_dequeue_next(pm, NULL, NULL);
    park_advance_time(pm, 26 * 3600);
    park_tick(pm);
    vehicule *cv = park_find(pm, "CARD-1"), *cs = park_find(pm, "CASH-1");
    CHECK(cv->charged > 0 && cs->charged == 0 && pm->prepaid_live > 0 && pm->rollover_total > 0);
    Bill bc = park_estimate(pm, cv), bs = park_estimate(pm, cs);
    CHECK(NEAR(bc.amount, bs.amount) && bc.due < bc.amount && NEAR(bs.due, bs.amount) && NEAR(bc.prepaid, cv->charged));
    double charged = cv->charged;
    CHECK(park_checkout(pm, "CARD-1", &bill) && NEAR(bill.prepaid, charged));
    CHECK(park_checkout(pm, "CASH-1", NULL) && NEAR(pm->prepaid_live, 0.0));
    ParkStats st;
    park_stats(pm, &st);
    CHECK(st.exits_total == 3 && st.revenue_total > 0 && st.revenue_today < st.revenue_total);

    /* ---------------------------------------------------------- module A: reservations */
    VehicleInfo r1 = info("r1", "RES-1", USER_VIP, USER_STANDARD, true, false);
    VehicleInfo r2 = info("r2", "RES-2", USER_VIP, USER_STANDARD, true, false);
    vehicule *rv;
    CHECK(park_reserve(pm, &r1, NULL, &rv) == RES_OK && rv->state == STATE_RESERVED && counters_ok(pm));
    CHECK(park_reserve(pm, &r2, NULL, NULL) == RES_OK);
    VehicleInfo nv = info("r3", "RES-3", USER_NORMAL, USER_STANDARD, true, false);
    CHECK(park_reserve(pm, &nv, NULL, NULL) == RES_NOT_VIP);
    CHECK(park_clock_in(pm, "RES-1") && rv->state == STATE_PARKED);
    park_advance_time(pm, 31 * 60);
    park_tick(pm);
    CHECK(park_find(pm, "RES-2") == NULL && park_find(pm, "RES-1") != NULL && counters_ok(pm));
    park_checkout(pm, "RES-1", NULL);
    CHECK(counters_ok(pm) && free_borrowed(pm) == 0);

    /* ---------------------------------------------------------- config + files */
    BlockSpec bs3[4];
    CHECK(park_parse_blocks("a:3x4, B:2X2", bs3, 4) == 2 && bs3[1].cols == 2 && bs3[0].letter == 'A');
    CHECK(park_parse_blocks("A:3x4,A:2x2", bs3, 4) == -1 && park_parse_blocks("junk", bs3, 4) == -1);
    ParkConfig cfg;
    park_config_default(&cfg);
    CHECK(park_config_validate(&cfg, msg, sizeof msg) == CFG_OK);
    CHECK(cfg.vip_monthly_fee == 30.0);
    ParkConfig bad2 = cfg; bad2.n_vip_acc = 0; bad2.n_vis_acc = 1;
    CHECK(park_config_validate(&bad2, msg, sizeof msg) == CFG_WARN_ACCESS);
    ParkConfig bad_fee = cfg; bad_fee.vip_monthly_fee = -1;
    CHECK(park_config_validate(&bad_fee, msg, sizeof msg) == CFG_ERR);
    CHECK(storage_save_config("/tmp/t.cfg", &cfg));
    ParkConfig back;
    CHECK(storage_load_config("/tmp/t.cfg", &back) && back.num_blocks == 2 && back.security_fee == 10.0 &&
          back.wrong_tolerance_min == 5 && back.hour_price == cfg.hour_price &&
          back.vip_monthly_fee == cfg.vip_monthly_fee);
    ParkingManager *pm_vip = make(1, 4, 0, 1, 1);
    CHECK(pm_vip && pm_vip->vip_monthly_fee == 30.0);
    CHECK(park_vip_subscribe(pm_vip, "vip-user", "VIP-PLATE") &&
          park_vip_subscribe(pm_vip, "vip-user-2", "VIP-PLATE-2"));
    CHECK(park_vip_is_active(pm_vip, "vip-user") && park_vip_subscriber_count(pm_vip) == 2);
    CHECK(park_vip_subscribe(pm_vip, "vip-user", "NEW-PLATE") && park_vip_subscriber_count(pm_vip) == 2);
    park_stats(pm_vip, &st);
    CHECK(st.vip_subscribers == 2 && NEAR(st.vip_subscription_daily_revenue, 2.0) &&
          NEAR(st.revenue_today, 2.0));
    ParkConfig vip_price_cfg;
    park_config_default(&vip_price_cfg);
    vip_price_cfg.vip_monthly_fee = 45.0;
    park_apply_pricing(pm_vip, &vip_price_cfg);
    park_stats(pm_vip, &st);
    CHECK(NEAR(st.vip_subscription_daily_revenue, 3.0) && NEAR(st.revenue_today, 3.0));
    ParkDailyStats vip_day_stats;
    CHECK(park_stats_for_day(pm_vip, park_now(pm_vip), &vip_day_stats) &&
          vip_day_stats.vip_subscription_revenue_available &&
          vip_day_stats.vip_subscribers == 2 &&
          NEAR(vip_day_stats.vip_subscription_revenue, 3.0));
    CHECK(storage_save_subscriptions("/tmp/t-vip.txt", pm_vip));
    ParkingManager *pm_vip_loaded = make(1, 4, 0, 1, 1);
    CHECK(storage_load_subscriptions("/tmp/t-vip.txt", pm_vip_loaded) == 2);
    CHECK(park_vip_is_active(pm_vip_loaded, "vip-user") && park_vip_subscriber_count(pm_vip_loaded) == 2);
    CHECK(park_vip_cancel(pm_vip_loaded, "vip-user") && !park_vip_is_active(pm_vip_loaded, "vip-user"));
    CHECK(!park_vip_cancel(pm_vip_loaded, "vip-user") && park_vip_subscriber_count(pm_vip_loaded) == 1);
    park_free(pm_vip_loaded);
    park_free(pm_vip);
    remove("/tmp/t.hist");
    park_set_history_file(pm, "/tmp/t.hist");
    VehicleInfo h1 = info("h1", "HIST-1", USER_NORMAL, USER_STANDARD, false, false);
    park_check_in(pm, &h1, NULL); park_dequeue_next(pm, NULL, NULL);
    park_checkout(pm, "HIST-1", &bill);
    ParkingManager *pm2 = make(1, 4, 0, 1, 1);
    CHECK(storage_load_history("/tmp/t.hist", pm2) == 1);
    park_stats(pm2, &st);
    CHECK(st.exits_total == 1 && st.revenue_total > 0 && st.by_type[2] == 1);

    remove("/tmp/t-daily.hist");
    SessionRec daily_rec = { 0 };
    daily_rec.user_type = USER_NORMAL;
    daily_rec.user_state = USER_STANDARD;
    daily_rec.vehicule_type = 0;
    daily_rec.flags = SESS_FINED;
    daily_rec.in = local_time(2025, 1, 2, 10, 0);
    daily_rec.out = local_time(2025, 1, 2, 11, 0);
    daily_rec.amount = 10.0;
    daily_rec.paid_before = 3.0;
    CHECK(storage_append_history("/tmp/t-daily.hist", &daily_rec));
    daily_rec.flags = 0;
    daily_rec.vehicule_type = 1;
    daily_rec.in = local_time(2025, 1, 2, 11, 0);
    daily_rec.out = local_time(2025, 1, 2, 13, 0);
    daily_rec.amount = 4.0;
    daily_rec.paid_before = 0.0;
    CHECK(storage_append_history("/tmp/t-daily.hist", &daily_rec));
    daily_rec.vehicule_type = 2;
    daily_rec.in = local_time(2025, 1, 3, 15, 0);
    daily_rec.out = local_time(2025, 1, 3, 17, 0);
    daily_rec.amount = 9.0;
    daily_rec.paid_before = 2.0;
    CHECK(storage_append_history("/tmp/t-daily.hist", &daily_rec));
    ParkingManager *pm_daily = make(1, 4, 0, 1, 1);
    CHECK(storage_load_history("/tmp/t-daily.hist", pm_daily) == 3);
    time_t *registered_days = NULL;
    size_t registered_count = 0;
    CHECK(park_history_dates(pm_daily, &registered_days, &registered_count) &&
          registered_count == 2 &&
          registered_days[0] == local_time(2025, 1, 3, 0, 0) &&
          registered_days[1] == local_time(2025, 1, 2, 0, 0));
    ParkDailyStats daily_stats;
    CHECK(park_stats_for_day(pm_daily, registered_days[1], &daily_stats) &&
          daily_stats.completed_stays == 2 && daily_stats.fined_stays == 1 &&
          NEAR(daily_stats.parking_revenue, 14.0) && NEAR(daily_stats.avg_stay_min, 90.0) &&
          !daily_stats.vip_subscription_revenue_available &&
          daily_stats.by_type[0] == 1 && daily_stats.by_type[1] == 1);
    CHECK(park_stats_for_day(pm_daily, registered_days[0], &daily_stats) &&
          daily_stats.completed_stays == 1 && NEAR(daily_stats.parking_revenue, 9.0) &&
          daily_stats.by_type[2] == 1);
    free(registered_days);
    park_free(pm_daily);
    remove("/tmp/t-daily.hist");

    FILE *legacy_file = fopen("/tmp/t3.hist", "wb");
    CHECK(legacy_file != NULL);
    const char old_magic[8] = { 'S', 'P', 'H', 'I', 'S', 'T', '0', '2' };
    SessionRec legacy_rec;
    memset(&legacy_rec, 0, sizeof legacy_rec);
    snprintf(legacy_rec.user_id, sizeof legacy_rec.user_id, "legacy");
    snprintf(legacy_rec.matricule, sizeof legacy_rec.matricule, "OLD-1");
    snprintf(legacy_rec.space_id, sizeof legacy_rec.space_id, "A01");
    legacy_rec.vehicule_type = 7;
    legacy_rec.user_state = USER_STANDARD;
    legacy_rec.in = 1000;
    legacy_rec.out = 1600;
    legacy_rec.amount = 1.5;
    CHECK(fwrite(old_magic, sizeof old_magic, 1, legacy_file) == 1);
    CHECK(fwrite(&legacy_rec, sizeof legacy_rec, 1, legacy_file) == 1);
    CHECK(fclose(legacy_file) == 0);
    ParkingManager *pm_legacy = make(1, 4, 0, 1, 1);
    CHECK(storage_load_history("/tmp/t3.hist", pm_legacy) == 1);
    park_stats(pm_legacy, &st);
    CHECK(st.by_type[VTYPE_LEGACY_START + 7] == 1);
    legacy_rec.vehicule_type = 0;
    CHECK(storage_append_history("/tmp/t3.hist", &legacy_rec));
    legacy_file = fopen("/tmp/t3.hist", "rb");
    char migrated_magic[8] = { 0 };
    CHECK(legacy_file && fread(migrated_magic, sizeof migrated_magic, 1, legacy_file) == 1);
    if (legacy_file) fclose(legacy_file);
    CHECK(!memcmp(migrated_magic, "SPHIST04", sizeof migrated_magic));
    ParkingManager *pm_migrated = make(1, 4, 0, 1, 1);
    CHECK(storage_load_history("/tmp/t3.hist", pm_migrated) == 2);
    park_stats(pm_migrated, &st);
    CHECK(st.by_type[VTYPE_LEGACY_START + 7] == 1 && st.by_type[0] == 1);

    FILE *v3_file = fopen("/tmp/t4.hist", "wb");
    CHECK(v3_file != NULL);
    const char v3_magic[8] = { 'S', 'P', 'H', 'I', 'S', 'T', '0', '3' };
    legacy_rec.vehicule_type = 17; /* old active type index 2 + 15 */
    CHECK(fwrite(v3_magic, sizeof v3_magic, 1, v3_file) == 1);
    CHECK(fwrite(&legacy_rec, sizeof legacy_rec, 1, v3_file) == 1);
    legacy_rec.vehicule_type = 7; /* old legacy type index */
    CHECK(fwrite(&legacy_rec, sizeof legacy_rec, 1, v3_file) == 1);
    CHECK(fclose(v3_file) == 0);
    ParkingManager *pm_v3 = make(1, 4, 0, 1, 1);
    CHECK(storage_load_history("/tmp/t4.hist", pm_v3) == 2);
    park_stats(pm_v3, &st);
    CHECK(st.by_type[2] == 1 && st.by_type[VTYPE_LEGACY_START + 7] == 1);
    legacy_rec.vehicule_type = 0;
    CHECK(storage_append_history("/tmp/t4.hist", &legacy_rec));
    v3_file = fopen("/tmp/t4.hist", "rb");
    memset(migrated_magic, 0, sizeof migrated_magic);
    CHECK(v3_file && fread(migrated_magic, sizeof migrated_magic, 1, v3_file) == 1);
    if (v3_file) fclose(v3_file);
    CHECK(!memcmp(migrated_magic, "SPHIST04", sizeof migrated_magic));
    ParkingManager *pm_v3_migrated = make(1, 4, 0, 1, 1);
    CHECK(storage_load_history("/tmp/t4.hist", pm_v3_migrated) == 3);
    park_stats(pm_v3_migrated, &st);
    CHECK(st.by_type[2] == 1 && st.by_type[0] == 1 && st.by_type[VTYPE_LEGACY_START + 7] == 1);

    /* an old / corrupted history file must never crash the app: it is moved aside */
    FILE *junk = fopen("/tmp/t2.hist", "wb");
    for (int k = 0; k < 400; k++) fputc((k * 37 + 11) & 0xff, junk);
    fclose(junk);
    remove("/tmp/t2.hist.old");
    ParkingManager *pm3 = make(1, 4, 0, 1, 1);
    CHECK(storage_load_history("/tmp/t2.hist", pm3) == 0);
    FILE *moved = fopen("/tmp/t2.hist.old", "rb");
    CHECK(moved != NULL);
    if (moved) fclose(moved);
    park_stats(pm3, &st);
    CHECK(st.exits_total == 0);
    park_free(pm3);
    park_free(pm_migrated);
    park_free(pm_legacy);
    park_free(pm_v3_migrated);
    park_free(pm_v3);

    /* journal is a stack: newest first, and non-destructive */
    int seen = 0;
    park_journal_foreach(pm, 5, cnt, &seen);
    CHECK(seen == 5);
    seen = 0;
    park_journal_foreach(pm, -1, cnt, &seen);
    CHECK(seen > 5);

    park_free(pm2);
    park_free(pm);
    remove("/tmp/t3.hist");
    remove("/tmp/t-vip.txt");
    remove("/tmp/t4.hist");
    vtype_shutdown();
    printf("OK - %d checks passed\n", checks);
    return 0;
}
