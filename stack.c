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
void *stack_top(stack *s)
{
    if (s == NULL || s->last_element == NULL) {
        return NULL;
    }
    return s->last_element->data;
}
void *stack_pop(stack *s)
{
    if ( s == NULL || s->last_element == NULL) {
        return NULL;
    }
    element *e = s->last_element;
    void *data = e->data;
    s->last_element = s->last_element->next; // my eyes cooked .com :)
    free(e);
    s->stack_size -= 1;
    return data;
}
int stack_push(stack *s, void *data)
{
    if (s == NULL || data == NULL) {
        return 0;
    }
    element *e = malloc(sizeof(element));
    if (e == NULL) {
        return 0;
    }
    e->data = data;
    e->next = s->last_element;
    s->last_element = e;
    s->stack_size += 1;
    return 1;
}
unsigned stack_size(stack *s)
{
    if (s == NULL) {
        return 0;
    }
    return s->stack_size;
}
int stack_is_empty(stack *s)
{
    return s == NULL || s->stack_size == 0;
}
//Be carful the data in element need to be freed manually || USE this only if you didn't create the data using malloc
void stack_free(stack *s)
{
    if (s == NULL) {
        return;
    }
    element *curr = s->last_element;
    while (curr!=NULL) {
        element *next = curr->next;
        free(curr);
        curr = next;
    }
    free(s);
}
//Go touch some grass bro