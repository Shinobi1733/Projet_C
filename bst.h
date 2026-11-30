//
// Created by amin on 11/29/2026.
//

#ifndef PROJET_C_BST_H
#define PROJET_C_BST_H

typedef struct bst_node {
    int val;
    struct bst_node *left;
    struct bst_node *right;
} bst_node;

typedef bst_node *bst_tree;

typedef void (*bst_visit_fn)(int val, void *user_data);

bst_node *bst_node_new(int val);
bst_tree bst_insert(bst_tree root, int val);
bst_node *bst_min_node(bst_tree root);
bst_tree bst_delete(bst_tree root, int val);
int bst_find(bst_tree root, int val);

void bst_foreach_prefix(bst_tree root, bst_visit_fn visit, void *user_data);
void bst_foreach_infix(bst_tree root, bst_visit_fn visit, void *user_data);
void bst_foreach_postfix(bst_tree root, bst_visit_fn visit, void *user_data);

unsigned bst_size(bst_tree root);
unsigned bst_height(bst_tree root);
void bst_free(bst_tree root);

#endif

