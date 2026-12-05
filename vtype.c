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
    const char *name;
    int leaf_id;
} TypeEntry;

/* BST values are indexes into this array; leaf_id is the stable app/storage type id. */
static const TypeEntry TYPE_ENTRIES[] = {
    { "E-bike", 0 },
    { "electric", -1 },
    { "E-scooter", 1 },
    { "cycles", -1 },
    { "Normal bike", 2 },
    { "manual", -1 },
    { "Normal scooter", 3 },
    { "2-wheeled", -1 },
    { "E-moto", 4 },
    { "electric", -1 },
    { "E-moped", 5 },
    { "motorcycles", -1 },
    { "Moto", 6 },
    { "normal (fuel)", -1 },
    { "Moped", 7 },
    { "Vehicle type", -1 },
    { "compact", 10 },
    { "hybrid", -1 },
    { "SUV", 11 },
    { "e_cars", -1 },
    { "compact", 12 },
    { "pure electric", -1 },
    { "SUV", 13 },
    { "light_cars", -1 },
    { "compact", 8 },
    { "fuel_cars", -1 },
    { "SUV", 9 },
    { "4-wheeled", -1 },
    { ">=6 seats", 14 },
    { "hybrid", -1 },
    { "van (or mini van)", 15 },
    { "e_heavy", -1 },
    { ">=6 seats", 16 },
    { "pure electric", -1 },
    { "van (or mini van)", 17 },
    { "heavy_cars (>4 seats)", -1 },
    { ">=6 seats", 18 },
    { "fuel_heavy", -1 },
    { "van (or mini van)", 19 }
};

#define TYPE_NODE_COUNT ((int)(sizeof TYPE_ENTRIES / sizeof TYPE_ENTRIES[0]))

/* Preorder insertion reconstructs the taxonomy shape using the in-order array indexes above. */
static const int TYPE_INSERT_ORDER[] = {
    15, 7, 3, 1, 0, 2, 5, 4, 6, 11, 9, 8, 10, 13, 12, 14,
    27, 23, 19, 17, 16, 18, 21, 20, 22, 25, 24, 26, 35, 31, 29, 28, 30, 33, 32, 34, 37, 36, 38
};

static bst_tree root = NULL;

static void build(void) {
    const size_t count = sizeof TYPE_INSERT_ORDER / sizeof TYPE_INSERT_ORDER[0];
    for (size_t i = 0; i < count; i++) {
        int index = TYPE_INSERT_ORDER[i];
        root = bst_insert(root, index);
        if (!root || !bst_find(root, index)) {
            bst_free(root);
            root = NULL;
            return;
        }
    }
}

void vtype_init(void) {
    if (root == NULL) build();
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

typedef struct { bst_visit_fn fn; void *user_data; } LeafVisit;

static void visit_leaf(int index, void *user_data) {
    if (index < 0 || index >= TYPE_NODE_COUNT) return;
    const TypeEntry *entry = &TYPE_ENTRIES[index];
    LeafVisit *visit = user_data;
    if (entry->leaf_id >= 0) visit->fn(entry->leaf_id, visit->user_data);
}

void vtype_foreach(bst_visit_fn fn, void *user_data) {
    if (!fn) return;
    LeafVisit visit = { fn, user_data };
    bst_foreach_infix(vtype_root(), visit_leaf, &visit);
}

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

static bool json_node(const bst_node *node, char **buf, size_t *len, size_t *cap) {
    if (!node || node->val < 0 || node->val >= TYPE_NODE_COUNT) return false;
    const TypeEntry *entry = &TYPE_ENTRIES[node->val];
    char tmp[160];
    int n = snprintf(tmp, sizeof tmp, "{\"id\":%d,\"name\":\"%s\",\"children\":",
                     entry->leaf_id, entry->name);
    if (n < 0 || (size_t)n >= sizeof tmp || !append_text(buf, len, cap, tmp)) return false;
    bool has_left = node->left != NULL;
    bool has_right = node->right != NULL;
    if (!append_text(buf, len, cap, "[")) return false;
    if (has_left && !json_node(node->left, buf, len, cap)) return false;
    if (has_left && has_right && !append_text(buf, len, cap, ",")) return false;
    if (has_right && !json_node(node->right, buf, len, cap)) return false;
    if (!append_text(buf, len, cap, "]")) return false;
    return append_text(buf, len, cap, "}");
}

char *vtype_json(void) {
    vtype_init();
    if (!root) return NULL;
    size_t len = 0, cap = 512;
    char *buf = malloc(cap);
    if (buf == NULL) return NULL;
    buf[0] = '\0';
    if (!json_node(root, &buf, &len, &cap)) {
        free(buf);
        return NULL;
    }
    return buf;
}
