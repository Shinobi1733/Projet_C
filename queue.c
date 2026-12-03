//
// Created by amin on 11/27/2026.
//
#include "queue.h"
#include <stdlib.h>

typedef struct element
{
    void *data;
    struct element *next;
} element;

typedef struct queue
{
    element *head;
    element *tail;
    unsigned queue_size;
} queue;

queue *queue_new(void)
{
    queue *q =malloc(sizeof(queue));
    if (q == NULL) {
        return NULL;
    }
    q->head = NULL;
    q->tail = NULL;
    q->queue_size = 0;
    return q;
}
void *queue_front(const queue *q)
{
    if (q == NULL || q->head == NULL) {
        return NULL;
    }
    return q->head->data;
}
void *queue_dequeue(queue *q)
{
    if (q == NULL || q->head == NULL) {
        return NULL;
    }
    void *data = q->head->data;
    element *e = q->head;
    q->head = q->head->next;
    free(e);
    if (q->head == NULL) {
        q->tail = NULL;
    }
    q->queue_size--;
    return data;
}
int queue_enqueue(queue *q, void *data)
{
    if (q == NULL) {
        return 0;
    }
    element *e = malloc(sizeof(element));
    if (e == NULL) {
        return 0;
    }
    e->data = data;
    e->next = NULL;
    if (q->tail == NULL) {
        q->head = e;
    }else {
        q->tail->next = e;
    }
    q->tail = e;
    q->queue_size++;
    return 1;
}
unsigned queue_size(const queue *q) {
    if (q == NULL) {
        return 0;
    }
    return q->queue_size;
}
int queue_is_empty(const queue *q) {
    return q==NULL || q->queue_size == 0;
}
void queue_foreach(const queue *q, queue_visit_fn fn, void *user_data) {
    if (q == NULL || fn == NULL) {
        return;
    }
    for (const element *e = q->head; e != NULL; e = e->next) {
        fn(e->data, user_data);
    }
}

int queue_remove(queue *q, void *data) {
    if (q == NULL) {
        return 0;
    }
    element *prev = NULL;
    for (element *e = q->head; e != NULL; prev = e, e = e->next) {
        if (e->data != data) {
            continue;
        }
        if (prev == NULL) {
            q->head = e->next;
        } else {
            prev->next = e->next;
        }
        if (q->tail == e) {
            q->tail = prev;
        }
        free(e);
        q->queue_size--;
        return 1;
    }
    return 0;
}

/* NOTE: frees the stored data too. Drain the queue with queue_dequeue() first
 * if the data is owned elsewhere. */
void queue_free(queue *q) {
    if (q == NULL) {
        return;
    }
    element *curr = q->head;
    while (curr!=NULL) {
        element *next = curr->next;
        free(curr->data);
        free(curr);
        curr = next;
    }
    free(q);
}