//
// Created by amin on 11/27/2026.
//
#include "list.h"
#include <stdlib.h>

typedef struct element
{
    void *data;
    struct element *next;
    struct element *prev;
} element;

typedef struct list
{
    element *head;
    element *tail;
    unsigned list_size;
} list;

list *list_new(void)
{
    list *l = malloc(sizeof(list));
    if (l == NULL) {
        return NULL;
    }
    l->head = NULL;
    l->tail = NULL;
    l->list_size = 0;
    return l;

}
void list_free(list *l)
{
    if (l == NULL) {
        return;
    }
    element *curr = l->head;
    while (curr!=NULL) {
        element *next = curr->next;
        free(curr->data);
        free(curr);
        curr = next;
    }
    free(l);
}
int list_push_front(list *l, void *data)
{
    if (l == NULL) {
        return 0;
    }
    element *e = malloc(sizeof(element));
    if (e == NULL) {
        return 0;
    }
    e->data = data;
    e->next = l->head;
    e->prev = NULL;
    if (l->head != NULL) {
        l->head->prev = e;
    }else {
        l->tail = e;
    }
    l->head = e;
    l->list_size++;
    return 1;
}
int list_push_back(list *l, void *data)
{
    if (l == NULL) {
        return 0;
    }
    element *e = malloc(sizeof(element));
    if (e == NULL) {
        return 0;
    }
    e->data = data;
    e->next = NULL;
    e->prev = l->tail;
    if (l->tail != NULL) {
        l->tail->next = e;
    }else {
        l->head = e;
    }
    l->tail = e;
    l->list_size++;
    return 1;
}
int list_insert_at(list *l,unsigned index, void *data) {
    if (l == NULL) {
        return 0;
    }
    if (index == 0) {
        return list_push_front(l, data);
    }
    if (index >= l->list_size) {
        return list_push_back(l, data);
    }
    element *e = malloc(sizeof(element));
    if (e == NULL) {
        return 0;
    }
    e->data = data;
    element *curr = l->head;
    for (unsigned i =0 ; i<index ; i++) {
        curr = curr->next;
    }
    e->next = curr;
    e->prev = curr->prev;
    e->prev->next = e;
    curr->prev = e;

    l->list_size++;
    return 1;
}
//Man i feel colures right now its 11:30 PM
void *list_pop_front(list *l) {
    if (l == NULL || l->head == NULL) {
        return NULL;
    }
    element *e = l->head;
    void *data = e->data;
    l->head = l->head->next;
    if (l->head == NULL) {
        l->tail = NULL;
    }else {
        l->head->prev = NULL;
    }
    l->list_size--;
    free(e);
    return data;

}
void *list_pop_back(list *l) {
    if (l == NULL || l->tail == NULL) {
        return NULL;
    }
    element *e = l->tail;
    void *data = e->data;
    l->tail = l->tail->prev;
    if (l->tail == NULL) {
        l->head = NULL;
    }else {
        l->tail->next = NULL;
    }
    l->list_size--;
    free(e);
    return data;
}
//silent suffering ....
void *list_remove_at(list *l, unsigned index) {
    if (l == NULL || l->head == NULL || index >= l->list_size) {
        return NULL;
    }
    if (index == 0) {
        return list_pop_front(l);
    }
    if (index == l->list_size-1) {
        return list_pop_back(l);
    }
    element *curr = l->head;
    for (unsigned i =0 ; i<index ; i++) {
        curr = curr->next;
    }
    void *data = curr->data;
    curr->prev->next = curr->next;
    curr->next->prev = curr->prev;
    l->list_size--;
    free(curr);
    return data;
}

void *list_front(const list *l) {
    if (l == NULL || l->head == NULL) {
        return NULL;
    }
    return l->head->data;
}
void *list_back(const list *l) {
    if (l == NULL || l->tail == NULL) {
        return NULL;
    }
    return l->tail->data;
}
void *list_get(const list *l, unsigned index) {
    if (l == NULL || l->head == NULL || index >= l->list_size) {
        return NULL;
    }
    element *curr = l->head;
    for (unsigned i =0 ; i<index ; i++) {
        curr = curr->next;
    }
    return curr->data;

}
unsigned list_size(const list *l) {
    if (l == NULL) {
        return 0;
    }
    return l->list_size;
}
int list_is_empty(const list *l) {
    return l == NULL || l->list_size == 0;
}

void list_foreach(const list *l, list_visit_fn fn, void *user_data) {
    if (l == NULL || fn == NULL) {
        return;
    }
    for (const element *e = l->head; e != NULL; e = e->next) {
        fn(e->data, user_data);
    }
}

int list_remove_ptr(list *l, const void *data) {
    if (l == NULL) {
        return 0;
    }
    for (element *e = l->head; e != NULL; e = e->next) {
        if (e->data != data) {
            continue;
        }
        if (e->prev) e->prev->next = e->next; else l->head = e->next;
        if (e->next) e->next->prev = e->prev; else l->tail = e->prev;
        l->list_size--;
        free(e);
        return 1;
    }
    return 0;
}
