#ifndef PROJET_C_VTYPE_H
#define PROJET_C_VTYPE_H

/* Active vehicle types follow the hierarchy in car_type.md. */
#include "bst.h"

#define VTYPE_ACTIVE_COUNT 20
#define VTYPE_ACTIVE_START 0
#define VTYPE_MAX VTYPE_ACTIVE_COUNT
#define VTYPE_LEGACY_START VTYPE_MAX
#define VTYPE_LEGACY_COUNT 15
#define VTYPE_TOTAL (VTYPE_MAX + VTYPE_LEGACY_COUNT)

void vtype_init(void);
void vtype_shutdown(void);
int vtype_count(void);                       /* selectable types in the project hierarchy */
const char *vtype_name(int id);              /* includes legacy names for stored history */
bst_tree vtype_root(void);
unsigned vtype_height(void);
void vtype_foreach(bst_visit_fn fn, void *user_data); /* active leaf ids in taxonomy order */
/* Hierarchical vehicle taxonomy as JSON; caller frees. */
char *vtype_json(void);

#endif
