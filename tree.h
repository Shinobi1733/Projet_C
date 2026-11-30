//
// Created by amin on 11/29/2026.
//

#ifndef PROJET_C_BINARY_TREE_H
#define PROJET_C_BINARY_TREE_H

typedef void (*tree_visit_fn)(void *data, void *user_data);
typedef int (*data_cmp_fn)(const void *a, const void *b);
typedef struct tree tree;

tree *tree_new(data_cmp_fn cmp);
//use this if only you used malloc to create data
void tree_free(tree *t);
//if data already exist this will return 0
int tree_insert(tree *t, void *data);
unsigned tree_size(const tree *t);
//these 3 functions take a function that you specify that get as parameters element data and other data you enter and apply it for all tree elements
void tree_foreach_prefix(const tree *t, tree_visit_fn visit, void *user_data);// prefix mean node-left-right
void tree_foreach_infix(const tree *t, tree_visit_fn visit, void *user_data);//infix mean left-node-right
void tree_foreach_postfix(const tree *t, tree_visit_fn visit, void *user_data);//postfix mean left-right-node

void *tree_find(const tree *t, const void *key);

unsigned tree_height(const tree *t);

int tree_delete(tree *t, const void *key);
#endif //PROJET_C_BINARY_TREE_H
