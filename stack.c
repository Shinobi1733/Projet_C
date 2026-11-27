//
// Created by amin on 11/27/2026.
//
#include "stack.h"
#include <stdlib.h>

typedef struct element
{
    void *data;
    struct element *next;
} element;

typedef struct stack
{
    element *last_element;
    unsigned stack_size;
} stack;

// free() can handle a NULL
//void means no parameters while stack *stack_new() means unspecified number of arguments
stack *stack_new(void)
{
    stack *s = malloc(sizeof(stack));
    if (s == NULL) {
        return NULL;
    }
    s->last_element = NULL;
    s->stack_size = 0;
    return s;
}

void *stack_top(const stack *s)
{
    if (s == NULL || s->last_element == NULL) {
        return NULL;
    }
    return s->last_element->data;
}
//Be carful you need to manage the heap deallocation alone
void *stack_pop(stack *s)
{
    if ( s == NULL || s->last_element == NULL) {
        return NULL;
    }
    void *data = s->last_element->data;
    element *e = s->last_element;
    s->last_element = s->last_element->next; // my eyes cooked .com :)
    free(e);
    s->stack_size--;
    return data;
}
//BE carful data need to be in the heap , this is means that you need to allocated it using malloc . data can be NULL
int stack_push(stack *s, void *data)
{
    if (s == NULL) {
        return 0;
    }
    element *e = malloc(sizeof(element));
    if (e == NULL) {
        return 0;
    }
    e->data = data;
    e->next = s->last_element;
    s->last_element = e;
    s->stack_size++;
    return 1;
}

unsigned stack_size(const stack *s)
{
    if (s == NULL) {
        return 0;
    }
    return s->stack_size;
}

int stack_is_empty(const stack *s)
{
    return s == NULL || s->stack_size == 0;
}
//Be carful this functions free the data and the elements from the heap
void stack_free(stack *s)
{
    if (s == NULL) {
        return;
    }
    element *curr = s->last_element;
    while (curr!=NULL) {
        element *next = curr->next;
        free(curr->data);
        free(curr);
        curr = next;
    }
    free(s);
}