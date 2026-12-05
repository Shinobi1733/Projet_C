#include "vtype.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const LEGACY_NAMES[VTYPE_LEGACY_COUNT] = {
    "Bus", "Camper van", "Compact car", "Convertible", "Electric car", "Hatchback", "Minibus", "Minivan",
    "Motorcycle", "Pickup truck", "Scooter", "Sedan", "SUV", "Truck", "Van"
};

static const char *const ACTIVE_NAMES[VTYPE_ACTIVE_COUNT] = {
    "E-bike", "E-scooter", "Normal bike", "Normal scooter",
    "E-moto", "E-moped", "Moto", "Moped",
    "Compact car (fuel)", "SUV (fuel)",
    "Compact car (hybrid)", "SUV (hybrid)",
    "Compact car (pure electric)", "SUV (pure electric)",
    ">=6 seats (hybrid)", "Van / mini van (hybrid)",
    ">=6 seats (pure electric)", "Van / mini van (pure electric)",
    ">=6 seats (fuel)", "Van / mini van (fuel)"
};

typedef struct {
    int id;
    const char *name;
    int left;
    int right;
} TypeNode;

static const TypeNode TYPE_TREE[] = {
    { -1, "Vehicle type", 1, 2 },
    { -1, "2-wheeled", 3, 4 },
    { -1, "4-wheeled", 5, 6 },
    { -1, "cycles", 7, 8 },
    { -1, "motorcycles", 9, 10 },
    { -1, "light_cars", 11, 12 },
    { -1, "heavy_cars (>4 seats)", 13, 14 },
    { -1, "electric", 15, 16 },
    { -1, "manual", 17, 18 },
    { -1, "electric", 19, 20 },
    { -1, "normal (fuel)", 21, 22 },
    { -1, "e_cars", 23, 24 },
    { -1, "fuel_cars", 25, 26 },
    { -1, "e_heavy", 27, 28 },
    { -1, "fuel_heavy", 29, 30 },
    { 0, "E-bike", -1, -1 },
    { 1, "E-scooter", -1, -1 },
    { 2, "Normal bike", -1, -1 },
    { 3, "Normal scooter", -1, -1 },
    { 4, "E-moto", -1, -1 },
    { 5, "E-moped", -1, -1 },
    { 6, "Moto", -1, -1 },
    { 7, "Moped", -1, -1 },
    { -1, "hybrid", 31, 32 },
    { -1, "pure electric", 33, 34 },
    { 8, "compact", -1, -1 },
    { 9, "SUV", -1, -1 },
    { -1, "hybrid", 35, 36 },
    { -1, "pure electric", 37, 38 },
    { 18, ">=6 seats", -1, -1 },
    { 19, "van (or mini van)", -1, -1 },
    { 10, "compact", -1, -1 },
    { 11, "SUV", -1, -1 },
    { 12, "compact", -1, -1 },
    { 13, "SUV", -1, -1 },
    { 14, ">=6 seats", -1, -1 },
    { 15, "van (or mini van)", -1, -1 },
    { 16, ">=6 seats", -1, -1 },
    { 17, "van (or mini van)", -1, -1 }
};

static bst_tree root = NULL;

/* Keep the indexed BST for the C app's selectable type list and course exercises. */
static void build(int lo, int hi) {
    if (lo > hi) return;
    int mid = (lo + hi) / 2;
    root = bst_insert(root, mid);
    build(lo, mid - 1);
    build(mid + 1, hi);
}

void vtype_init(void) {
    if (root == NULL) build(VTYPE_ACTIVE_START, VTYPE_MAX - 1);
}
void vtype_shutdown(void) { bst_free(root); root = NULL; }
int vtype_count(void) { return VTYPE_ACTIVE_COUNT; }
const char *vtype_name(int id) {
    if (id >= VTYPE_ACTIVE_START && id < VTYPE_MAX) return ACTIVE_NAMES[id - VTYPE_ACTIVE_START];
    if (id >= VTYPE_LEGACY_START && id < VTYPE_TOTAL) return LEGACY_NAMES[id - VTYPE_LEGACY_START];
    return "Unknown";
}
bst_tree vtype_root(void) { vtype_init(); return root; }
unsigned vtype_height(void) { return bst_height(vtype_root()); }
void vtype_foreach(bst_visit_fn fn, void *user_data) { bst_foreach_infix(vtype_root(), fn, user_data); }

static bool append_text(char **buf, size_t *len, size_t *cap, const char *text) {
    size_t n = strlen(text);
    if (n > (size_t)-1 - *len - 1) return false;
    size_t needed = *len + n + 1;
    if (needed > *cap) {
        size_t next = *cap;
        while (next < needed) {
            if (next > (size_t)-1 / 2) { next = needed; break; }
            next *= 2;
        }
        char *grown = realloc(*buf, next);
        if (grown == NULL) return false;
        *buf = grown;
        *cap = next;
    }
    memcpy(*buf + *len, text, n + 1);
    *len += n;
    return true;
}

static bool json_node(int index, char **buf, size_t *len, size_t *cap) {
    const TypeNode *node = &TYPE_TREE[index];
    char tmp[160];
    int n = snprintf(tmp, sizeof tmp, "{\"id\":%d,\"name\":\"%s\",\"children\":[",
                     node->id, node->name);
    if (n < 0 || (size_t)n >= sizeof tmp || !append_text(buf, len, cap, tmp)) return false;
    if (node->left >= 0) {
        if (!json_node(node->left, buf, len, cap) ||
            !append_text(buf, len, cap, ",") ||
            !json_node(node->right, buf, len, cap)) return false;
    }
    return append_text(buf, len, cap, "]}");
}

char *vtype_json(void) {
    size_t len = 0, cap = 512;
    char *buf = malloc(cap);
    if (buf == NULL) return NULL;
    buf[0] = '\0';
    if (!json_node(0, &buf, &len, &cap)) {
        free(buf);
        return NULL;
    }
    return buf;
}
