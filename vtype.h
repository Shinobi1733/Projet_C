#ifndef PROJET_C_VTYPE_H
#define PROJET_C_VTYPE_H

/*
 * Vehicle types (car_type.md / Chapitre 8).
 * The names live in ONE constant sorted array; the binary search tree (bst.h) stores only the
 * INDEX of each name. A customer walks the tree from the root and, at each node, either says
 * "this is my type" or goes to the left (alphabetically before) / right (after) child.
 */
#include "bst.h"

#define VTYPE_MAX 15

void vtype_init(void);                       /* builds the BST once (called lazily) */
void vtype_shutdown(void);
int vtype_count(void);
const char *vtype_name(int id);              /* "Unknown" if out of range */
bst_tree vtype_root(void);
unsigned vtype_height(void);
void vtype_foreach(bst_visit_fn fn, void *user_data);     /* infix = alphabetical order */
/* Whole tree as JSON {"id":7,"name":"Minivan","l":{...},"r":{...}} - caller frees. */
char *vtype_json(void);

#endif
