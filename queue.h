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


#endif //PROJET_C_QUEUE_H
