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
    element *front;
    element *back;
    unsigned queue_size;
} queue;

queue *queue_new(void) {
    queue *q = (queue *) malloc(sizeof(queue));
    if (q == NULL)
};
void *queue_front(const queue *q);
int queue_enqueue(queue *q, void *data);
unsigned queue_size(const queue *q);
int queue_is_empty(const queue *q);
