//
// Created by shinobi1733 on 11/29/26.
//

#ifndef PROJET_C_PARK_H
#define PROJET_C_PARK_H

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <time.h>
#include "queue.h"  /* Your generic queue header */

/* Enums for Type and State Management */
typedef enum { USER_NORMAL, USER_VIP } UserType;
typedef enum { USER_ACCESSIBILITY, USER_STANDARD } UserState;
typedef enum { STATE_PARKED, STATE_RESERVED, STATE_OVERSTAYED } VehicleState;

struct space;

/* Vehicle Structure */
typedef struct vehicule {
    char user_id[10];
    UserState user_state;
    UserType user_type;
    char matricule[10];
    char vehicule_type;
    time_t entry_date;
    time_t clock_in_date;
    time_t clock_out_date;
    char chosen_block_letter;
    struct space *chosen_space;
    bool accepts_terms; /* Terms & Conditions flag for accessibility fallback */
} vehicule;

/* Parking Space Structure */
typedef struct space {
    UserState space_state; /* USER_ACCESSIBILITY or USER_STANDARD */
    UserType space_type;   /* USER_VIP or USER_NORMAL */
    int row;
    int col;
    vehicule *voiture;     /* NULL = free space */
} space;

/* Block Structure */
typedef struct block {
    int fvs;
    int favs;
    int fes;
    int faes;
    char block_letter;     /* e.g., 'A', 'B' */
    int block_lines;
    int block_rows;
    space **espace;        /* 2D dynamic matrix */
} block;

/* Parking Manager containing Counters, Blocks, and Queues */
typedef struct ParkingManager {
    int fvs;   /* Free VIP Standard Spaces */
    int favs;  /* Free VIP Accessibility Spaces */
    int fes;   /* Free Visitor Standard Spaces */
    int faes;  /* Free Visitor Accessibility Spaces */

    int num_blocks;
    block *blocks;

    queue *vip_queue;      /* Using your queue structure from queue.h */
    queue *visitor_queue;  /* Using your queue structure from queue.h */
    queue *shedulers_queue;
} ParkingManager;

/* -------------------------------------------------------------
 * Space Finder & Matrix Allocation Helpers (Chapitre 4)
 * ------------------------------------------------------------- */
/* Function Prototypes */


block create_block(char letter, int lines, int cols,int fvs,int favs,int fes,int faes);

void append_space(space *espace,vehicule *vehicle);
void append_block(block *b, int row, int col, vehicule *v);

ParkingManager create_parking_manager();

void append_parking_manager(ParkingManager *vm, block *b);

void free_block(block *b);

#endif //PROJET_C_PARK_H
