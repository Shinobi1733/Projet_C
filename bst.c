//
// Created by amin on 11/29/2026.
//
#include <stdlib.h>
#include "bst.h"

bst_node *bst_node_new(int val) {
    bst_node *node = malloc(sizeof(bst_node));
    if (node == NULL) {
        return NULL;
    }
    node->val = val;
    node->left = NULL;
    node->right = NULL;
    return node;
}

bst_tree bst_insert(bst_tree root, int val) {
    if (root == NULL) {
        return bst_node_new(val);
    }
    if (val < root->val) {
        root->left = bst_insert(root->left, val);
    } else if (val > root->val) {
        root->right = bst_insert(root->right, val);
    }
    return root;
}

bst_node *bst_min_node(bst_tree root) {
    while (root != NULL && root->left != NULL) {
        root = root->left;
    }
    return root;
}

bst_tree bst_delete(bst_tree root, int val) {
    if (root == NULL) {
        return NULL;
    }

    if (val < root->val) {
        root->left = bst_delete(root->left, val);
    } else if (val > root->val) {
        root->right = bst_delete(root->right, val);
    } else {
        if (root->left == NULL) {
            bst_node *tmp = root->right;
            free(root);
            return tmp;
        }
        if (root->right == NULL) {
            bst_node *tmp = root->left;
            free(root);
            return tmp;
        }

        bst_node *succ = bst_min_node(root->right);
        root->val = succ->val;
        root->right = bst_delete(root->right, succ->val);
    }

    return root;
}

int bst_find(bst_tree root, int val) {
    if (root == NULL) {
        return 0;
    }
    if (val == root->val) {
        return 1;
    }
    if (val < root->val) {
        return bst_find(root->left, val);
    }
    return bst_find(root->right, val);
}

void bst_foreach_prefix(bst_tree root, bst_visit_fn visit, void *user_data) {
    if (root == NULL || visit == NULL) {
        return;
    }
    visit(root->val, user_data);
    bst_foreach_prefix(root->left, visit, user_data);
    bst_foreach_prefix(root->right, visit, user_data);
}

void bst_foreach_infix(bst_tree root, bst_visit_fn visit, void *user_data) {
    if (root == NULL || visit == NULL) {
        return;
    }
    bst_foreach_infix(root->left, visit, user_data);
    visit(root->val, user_data);
    bst_foreach_infix(root->right, visit, user_data);
}

void bst_foreach_postfix(bst_tree root, bst_visit_fn visit, void *user_data) {
    if (root == NULL || visit == NULL) {
        return;
    }
    bst_foreach_postfix(root->left, visit, user_data);
    bst_foreach_postfix(root->right, visit, user_data);
    visit(root->val, user_data);
}

unsigned bst_size(bst_tree root) {
    if (root == NULL) {
        return 0;
    }
    return 1 + bst_size(root->left) + bst_size(root->right);
}

unsigned bst_height(bst_tree root) {
    if (root == NULL) {
        return 0;
    }
    const unsigned left_h = bst_height(root->left);
    const unsigned right_h = bst_height(root->right);
    return 1 + (left_h > right_h ? left_h : right_h);
}

void bst_free(bst_tree root) {
    if (root == NULL) {
        return;
    }
    bst_free(root->left);
    bst_free(root->right);
    free(root);
}