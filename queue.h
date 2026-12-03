//
// Created by amin on 11/27/2026.
//

#ifndef PROJET_C_QUEUE_H
#define PROJET_C_QUEUE_H

typedef struct queue queue;

queue *queue_new(void);
void queue_free(queue *q);
int queue_enqueue(queue *q, void *data);
void *queue_dequeue(queue *q);
void *queue_front(const queue *q);
unsigned queue_size(const queue *q);
int queue_is_empty(const queue *q);

/* Visit every element from head to tail (read-only traversal). */
typedef void (*queue_visit_fn)(void *data, void *user_data);
void queue_foreach(const queue *q, queue_visit_fn fn, void *user_data);
/* Remove the first node whose data pointer == data (data itself is NOT freed).
 * Returns 1 if removed, 0 otherwise. Used when a queued vehicle leaves or bypasses. */
int queue_remove(queue *q, void *data);


#endif //PROJET_C_QUEUE_H
