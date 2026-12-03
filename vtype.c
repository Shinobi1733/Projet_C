#include "vtype.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* constant, sorted: the BST ordering by index == alphabetical ordering */
static const char *const VT_NAMES[VTYPE_MAX] = {
    "Bus", "Camper van", "Compact car", "Convertible", "Electric car", "Hatchback", "Minibus", "Minivan",
    "Motorcycle", "Pickup truck", "Scooter", "Sedan", "SUV", "Truck", "Van"
};

static bst_tree root = NULL;

/* insert the median first so the tree is perfectly balanced (height 4 for 15 types) */
static void build(int lo, int hi) {
    if (lo > hi) return;
    int mid = (lo + hi) / 2;
    root = bst_insert(root, mid);
    build(lo, mid - 1);
    build(mid + 1, hi);
}

void vtype_init(void) {
    if (root == NULL) build(0, VTYPE_MAX - 1);
}
void vtype_shutdown(void) { bst_free(root); root = NULL; }
int vtype_count(void) { return VTYPE_MAX; }
const char *vtype_name(int id) { return id >= 0 && id < VTYPE_MAX ? VT_NAMES[id] : "Unknown"; }
bst_tree vtype_root(void) { vtype_init(); return root; }
unsigned vtype_height(void) { return bst_height(vtype_root()); }
void vtype_foreach(bst_visit_fn fn, void *user_data) { bst_foreach_infix(vtype_root(), fn, user_data); }

static void json_node(const bst_node *n, char **buf, size_t *len, size_t *cap) {
    char tmp[96];
    int k = n ? snprintf(tmp, sizeof tmp, "{\"id\":%d,\"name\":\"%s\",\"l\":", n->val, vtype_name(n->val)) : 4;
    if (n == NULL) { strcpy(tmp, "null"); }
    while (*len + 96 >= *cap) { *cap *= 2; *buf = realloc(*buf, *cap); }
    memcpy(*buf + *len, tmp, (size_t)k);
    *len += (size_t)k;
    if (n == NULL) return;
    json_node(n->left, buf, len, cap);
    while (*len + 16 >= *cap) { *cap *= 2; *buf = realloc(*buf, *cap); }
    *len += (size_t)sprintf(*buf + *len, ",\"r\":");
    json_node(n->right, buf, len, cap);
    *len += (size_t)sprintf(*buf + *len, "}");
}

char *vtype_json(void) {
    size_t len = 0, cap = 512;
    char *buf = malloc(cap);
    if (buf == NULL) return NULL;
    json_node(vtype_root(), &buf, &len, &cap);
    buf[len] = '\0';
    return buf;
}
