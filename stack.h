#pragma once
typedef struct stack stack;

stack *stack_new();
void stack_free(stack *);
int stack_push(stack *, void *);
void *stack_pop(stack *);
void *stack_top(stack *);
unsigned stack_size(stack *stack);
int stack_is_empty(stack *);