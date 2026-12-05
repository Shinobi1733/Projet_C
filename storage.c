#include "storage.h"
#include "vtype.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool storage_save_config(const char *path, const ParkConfig *cfg) {
    FILE *f = fopen(path, "wt");
    if (f == NULL) return false;
    char blocks[128];
    park_blocks_to_string(cfg, blocks, sizeof blocks);
    fprintf(f, "blocks=%s\n", blocks);
    fprintf(f, "vip_std=%d\nvip_acc=%d\nvis_acc=%d\n", cfg->n_vip_std, cfg->n_vip_acc, cfg->n_vis_acc);
    fprintf(f, "vip_ids=%s\nacc_vip_ids=%s\nacc_vis_ids=%s\n", cfg->vip_ids, cfg->acc_vip_ids, cfg->acc_vis_ids);
    fprintf(f, "offset=%.3f\nhour_price=%.3f\n", cfg->offset, cfg->hour_price);
    fprintf(f, "vip_queue_cap=%d\nvisitor_queue_cap=%d\nlanes=%d\n", cfg->vip_queue_cap, cfg->visitor_queue_cap, cfg->lanes);
    fprintf(f, "reserve_timeout_min=%d\nsecurity_fee=%.3f\nwrong_tolerance_min=%d\n", cfg->reserve_timeout_min,
            cfg->security_fee, cfg->wrong_tolerance_min);
    fprintf(f, "web_lan=%d\n", cfg->web_lan ? 1 : 0);
    return fclose(f) == 0;
}

static void copy_str(char *dst, size_t n, const char *src) { snprintf(dst, n, "%s", src); }

bool storage_load_config(const char *path, ParkConfig *cfg) {
    park_config_default(cfg);
    FILE *f = fopen(path, "rt");
    if (f == NULL) return false;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *val = strchr(line, '=');
        if (val == NULL) continue;
        *val++ = '\0';
        if (!strcmp(line, "blocks")) {
            BlockSpec tmp[MAX_BLOCKS];
            int n = park_parse_blocks(val, tmp, MAX_BLOCKS);
            if (n > 0) { memcpy(cfg->blocks, tmp, sizeof tmp); cfg->num_blocks = n; }
        }
        else if (!strcmp(line, "vip_std")) cfg->n_vip_std = atoi(val);
        else if (!strcmp(line, "vip_acc")) cfg->n_vip_acc = atoi(val);
        else if (!strcmp(line, "vis_acc")) cfg->n_vis_acc = atoi(val);
        else if (!strcmp(line, "vip_ids")) copy_str(cfg->vip_ids, IDS_LEN, val);
        else if (!strcmp(line, "acc_vip_ids")) copy_str(cfg->acc_vip_ids, IDS_LEN, val);
        else if (!strcmp(line, "acc_vis_ids")) copy_str(cfg->acc_vis_ids, IDS_LEN, val);
        else if (!strcmp(line, "offset")) cfg->offset = atof(val);
        else if (!strcmp(line, "hour_price")) cfg->hour_price = atof(val);
        else if (!strcmp(line, "vip_queue_cap")) cfg->vip_queue_cap = atoi(val);
        else if (!strcmp(line, "visitor_queue_cap")) cfg->visitor_queue_cap = atoi(val);
        else if (!strcmp(line, "lanes")) cfg->lanes = atoi(val);
        else if (!strcmp(line, "reserve_timeout_min")) cfg->reserve_timeout_min = atoi(val);
        else if (!strcmp(line, "security_fee")) cfg->security_fee = atof(val);
        else if (!strcmp(line, "web_lan")) cfg->web_lan = atoi(val) != 0;
        else if (!strcmp(line, "wrong_tolerance_min")) cfg->wrong_tolerance_min = atoi(val);
    }
    fclose(f);
    return true;
}

/* history.dat = 8-byte magic header + fixed-size SessionRec records. */
static const char HIST_MAGIC[8] = { 'S', 'P', 'H', 'I', 'S', 'T', '0', '3' };
static const char HIST_MAGIC_V2[8] = { 'S', 'P', 'H', 'I', 'S', 'T', '0', '2' };
#define MAX_TIME 4102444800LL      /* year 2100 */

static bool rec_valid(SessionRec *r, bool legacy_format) {
    r->user_id[ID_LEN - 1] = r->matricule[PLATE_LEN - 1] = r->space_id[SPACE_ID_LEN - 1] = '\0';
    int max_type = legacy_format ? VTYPE_LEGACY_COUNT : VTYPE_TOTAL;
    return r->in > 0 && r->out >= r->in && r->out < MAX_TIME && isfinite(r->amount) && r->amount >= 0 && r->amount < 1e7 &&
           isfinite(r->paid_before) && r->paid_before >= 0 && isfinite(r->fines) && r->fines >= 0 &&
           r->vehicule_type >= 0 && r->vehicule_type < max_type && (r->user_type == 0 || r->user_type == 1) &&
           (r->user_state == 0 || r->user_state == 1) && r->flags >= 0 && r->flags < 8;
}

/* Returns an open file positioned after its header and identifies old vehicle IDs. */
static FILE *open_history_read(const char *path, bool *legacy_format) {
    *legacy_format = false;
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    char magic[8];
    if (fread(magic, sizeof magic, 1, f) == 1) {
        if (memcmp(magic, HIST_MAGIC, sizeof magic) == 0) return f;
        if (memcmp(magic, HIST_MAGIC_V2, sizeof magic) == 0) {
            *legacy_format = true;
            return f;
        }
    }
    fclose(f);
    char old[600];
    snprintf(old, sizeof old, "%s.old", path);
    remove(old);
    rename(path, old);                                   /* keep the unknown file, start a fresh history */
    return NULL;
}

static bool migrate_legacy_history(const char *path) {
    char tmp[600];
    if (snprintf(tmp, sizeof tmp, "%s.v3tmp", path) >= (int)sizeof tmp) return false;
    FILE *src = fopen(path, "rb");
    if (src == NULL) return false;
    char magic[8];
    if (fread(magic, sizeof magic, 1, src) != 1 || memcmp(magic, HIST_MAGIC_V2, sizeof magic) != 0) {
        fclose(src);
        return false;
    }
    FILE *dst = fopen(tmp, "wb");
    if (dst == NULL) { fclose(src); return false; }
    bool ok = fwrite(HIST_MAGIC, sizeof HIST_MAGIC, 1, dst) == 1;
    SessionRec rec;
    while (ok && fread(&rec, sizeof rec, 1, src) == 1) {
        if (!rec_valid(&rec, true)) continue;
        rec.vehicule_type += VTYPE_LEGACY_START;
        ok = fwrite(&rec, sizeof rec, 1, dst) == 1;
    }
    if (ferror(src)) ok = false;
    if (fclose(src) != 0) ok = false;
    if (fclose(dst) != 0) ok = false;
    if (ok && rename(tmp, path) == 0) return true;
    remove(tmp);
    return false;
}

bool storage_append_history(const char *path, const SessionRec *rec) {
    bool legacy_format = false;
    FILE *probe = open_history_read(path, &legacy_format);
    if (probe) fclose(probe);
    if (legacy_format && !migrate_legacy_history(path)) return false;
    FILE *f = fopen(path, "ab");
    if (f == NULL) return false;
    bool ok = true;
    if (ftell(f) == 0) ok = fwrite(HIST_MAGIC, sizeof HIST_MAGIC, 1, f) == 1;
    ok = ok && fwrite(rec, sizeof *rec, 1, f) == 1;
    return fclose(f) == 0 && ok;
}

int storage_load_history(const char *path, ParkingManager *pm) {
    bool legacy_format = false;
    FILE *f = open_history_read(path, &legacy_format);
    if (f == NULL) return 0;
    SessionRec rec;
    int n = 0;
    while (fread(&rec, sizeof rec, 1, f) == 1)
        if (rec_valid(&rec, legacy_format)) {
            if (legacy_format) rec.vehicule_type += VTYPE_LEGACY_START;
            park_history_add(pm, &rec);
            n++;
        }
    fclose(f);
    return n;
}
