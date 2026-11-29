//
// Created by amin on 11/29/2026.
//
#include <stdlib.h>
#include "tree.h"
typedef struct element {
    void *data;
    struct element *left;
    struct element *right;
}element;

typedef struct tree {
    element *root;
    data_cmp_fn cmp;
    unsigned tree_size;
} tree;

tree *tree_new(data_cmp_fn cmp) {
    if (cmp == NULL) {
        return NULL;
    }
    tree *t = malloc(sizeof(tree));
    if (t==NULL) {
        return NULL;
    }
    t->root = NULL;
    t->cmp = cmp;
    t->tree_size = 0;
    return t;
}

unsigned tree_size(const tree *t) {
    if (t==NULL) {
        return 0;
    }
    return t->tree_size;
}

static int element_insert(element **e_ptr, void *data, data_cmp_fn cmp) {
    if (*e_ptr == NULL) {
        element *el = malloc(sizeof(element));
        if (el == NULL) {
            return 0;
        }
        el->data = data;
        el->left = NULL;
        el->right = NULL;
        *e_ptr = el;
        return 1;
    }

    const int order = cmp(data, (*e_ptr)->data);
    if (order < 0) {
        return element_insert(&(*e_ptr)->left, data, cmp);
    }
    if (order > 0) {
        return element_insert(&(*e_ptr)->right, data, cmp);
    }
    return 0;
}
int tree_insert(tree *t, void *data) {
    if (t==NULL || t->cmp == NULL) {
        return 0;
    }
    if(element_insert(&(t->root), data,t->cmp)) {
        (t->tree_size)++;
        return 1;
    }
    return 0;
}

static void element_infix(const element *e, tree_visit_fn visit, void *user_data) {
    if (e == NULL) {
        return;
    }
    element_infix(e->left, visit, user_data);
    visit(e->data, user_data);
    element_infix(e->right, visit, user_data);
}
void tree_foreach_infix(const tree *t, tree_visit_fn visit, void *user_data) {
    if (t==NULL || visit == NULL) {
        return;
    }
    element_infix(t->root, visit, user_data);
}

static void element_prefix(const element *e, tree_visit_fn visit, void *user_data) {
    if (e == NULL) {
        return;
    }
    visit(e->data, user_data);
    element_prefix(e->left, visit, user_data);
    element_prefix(e->right, visit, user_data);
}
void tree_foreach_prefix(const tree *t, tree_visit_fn visit, void *user_data) {
    if (t==NULL || visit == NULL) {
        return;
    }
    element_prefix(t->root, visit, user_data);
}

static void element_postfix(const element *e, tree_visit_fn visit, void *user_data) {
    if (e == NULL) {
        return;
    }
    element_postfix(e->left, visit, user_data);
    element_postfix(e->right, visit, user_data);
    visit(e->data, user_data);
}
void tree_foreach_postfix(const tree *t, tree_visit_fn visit, void *user_data) {
    if (t==NULL || visit == NULL) {
        return;
    }
    element_postfix(t->root, visit, user_data);
}

static void *element_find(const element *e, const void *data, data_cmp_fn cmp) {
    if (e == NULL) {
        return NULL;
    }

    const int order = cmp(data, e->data);
    if (order < 0) {
        return element_find(e->left, data, cmp);
    }
    if (order > 0) {
        return element_find(e->right, data, cmp);
    }
    return e->data;
}
void *tree_find(const tree *t, const void *key) {
    if (t == NULL || t->cmp == NULL || key == NULL) {
        return NULL;
    }
    return element_find(t->root, key, t->cmp);
}

static element **min_element_ptr(element **e_ptr) {
    while (*e_ptr != NULL && (*e_ptr)->left != NULL) {
        e_ptr = &(*e_ptr)->left;
    }
    return e_ptr;
}
static int element_delete(element **e_ptr, const void *key, data_cmp_fn cmp) {
    if (*e_ptr == NULL) {
        return 0;
    }
    const int order = cmp(key, (*e_ptr)->data);
    if (order < 0) {
        return element_delete(&(*e_ptr)->left, key, cmp);
    }
    if (order > 0) {
        return element_delete(&(*e_ptr)->right, key, cmp);
    }
    element *target =*e_ptr;
    if ((*e_ptr)->left == NULL) {
        *e_ptr=target->right;
        free(target->data);
        free(target);
        return 1;
    }
    if ((*e_ptr)->right == NULL) {
        *e_ptr=target->left;
        free(target->data);
        free(target);
        return 1;
    }

    element **succ_ptr = min_element_ptr(&target->right);
    element *succ = *succ_ptr;

    free(target->data);
    target->data = succ->data;

    *succ_ptr = succ->right;
    free(succ);
    return 1;
}
int tree_delete(tree *t, const void *key) {
    if (t == NULL || t->cmp == NULL || t->tree_size == 0 || key == NULL) {
        return 0;
    }
    if (!element_delete(&t->root, key, t->cmp)) {
        return 0;
    }
    t->tree_size--;
    return 1;
}

static unsigned element_height(const element *e) {
    if (e == NULL) {
        return 0;
    }
    const unsigned lh = element_height(e->left);
    const unsigned rh = element_height(e->right);
    return 1 + (lh > rh ? lh : rh );
}
unsigned tree_height(const tree *t) {
    if (t == NULL) {
        return 0;
    }
    return element_height(t->root);
}

static void elements_free(element *e) {
    if (e==NULL) {
        return;
    }
    elements_free(e->left);
    elements_free(e->right);
    free(e->data);
    free(e);
}
void tree_free(tree *t) {
    if (t==NULL) {
        return;
    }
    elements_free(t->root);
    free(t);
}