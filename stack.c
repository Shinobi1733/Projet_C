
#include "stack.h"

#include <stdlib.h>

int push(stack **top, void *data) {
    if (top == NULL) {
        return 0;
    }

    stack *node = malloc(sizeof *node);
    if (node == NULL) {
        return 0;
    }

    node->data = data;
    node->next = *top;
    *top = node;
    return 1;
}

void *pop(stack **top) {
    if (top == NULL || *top == NULL) {
        return NULL;
    }

    stack *node = *top;
    void *data = node->data;
    *top = node->next;
    free(node);
    return data;
}

void *peek(const stack *top) {
    return top == NULL ? NULL : top->data;
}

void clear(stack **top) {
    if (top == NULL) {
        return;
    }

    while (*top != NULL) {
        stack *node = *top;
        *top = node->next;
        free(node);
    }
}
