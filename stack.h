//
// Created by shinobi1733 on 11/26/26.
//
#pragma once


typedef struct stack {
    void *data;
    struct stack *next;
} stack;

/* Initialize with: stack *top = NULL;
 * push returns 1 on success and 0 if allocation fails or top is NULL.
 * pop/peek return NULL when empty (also when the stored data is NULL).
 * They free/remove stack nodes, but do not free the data they point to.
 */
int push(stack **top, void *data);
void *pop(stack **top);
void *peek(const stack *top);
void clear(stack **top);
