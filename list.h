//
// Created by amin on 11/27/2026.
//

#ifndef PROJET_C_LINKED_LIST_H
#define PROJET_C_LINKED_LIST_H

typedef struct list list;

list *list_new(void);
void list_free(list *l);
int list_push_front(list *l, void *data);
int list_push_back(list *l, void *data);
int list_insert_at(list *l,unsigned index, void *data);
void *list_pop_front(list *l);
void *list_pop_back(list *l);
void *list_remove_at(list *l, unsigned index);
void *list_front(const list *l);
void *list_back(const list *l);
void *list_get(const list *l, unsigned index);
unsigned list_size(const list *l);
int list_is_empty(const list *l);

typedef void (*list_visit_fn)(void *data, void *user_data);
void list_foreach(const list *l, list_visit_fn fn, void *user_data);
/* Remove the first node whose data pointer == data (data NOT freed). 1 = removed. */
int list_remove_ptr(list *l, const void *data);

#endif //PROJET_C_LINKED_LIST_H
