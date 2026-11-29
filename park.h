//
// Created by shinobi1733 on 11/29/26.
//

#ifndef PROJET_C_PARK_H
#define PROJET_C_PARK_H

#include <time.h>

typedef enum { USER_NORMAL, USER_VIP } UserType;
typedef enum { USER_ACCESSIBILITY,USER_STANDARD } UserState;
typedef enum { SPACE_NORMAL, SPACE_ACCESSIBILITY } SpaceType;
typedef enum { STATE_PARKED, STATE_RESERVED, STATE_OVERSTAYED } VehicleState;


typedef struct vehicule {
    char user_id[10];
    UserState user_state;
    UserType user_type;
    char matricule[10];
    char vehicule_type[10];
    time_t entry_date;
    time_t clock_in_date;
    time_t clock_out_date;
} vehicule;

typedef struct space {
    SpaceType space_type;
    UserType user_type;
    int row;
    int col;
    vehicule* voiture;  //NULL = free
} space;

typedef struct block {
    char block_letter;  // exemple 'A', 'B'
    int block_lines;
    int block_rows;
    space **espace;     //Dynamically allocated matrix
} block;

#include <stdio.h>
#include <stdlib.h>

block create_block(char letter, int lines, int cols);

#endif //PROJET_C_PARK_H
