#ifndef STACK_H
#define STACK_H

typedef struct stack stack;

stack *stack_new(void);
void stack_free(stack *s);
int stack_push(stack *s, void *data);
void *stack_pop(stack *s);
void *stack_top(const stack *s);
unsigned stack_size(const stack *s);
int stack_is_empty(const stack *s);

#endif /* STACK_H */