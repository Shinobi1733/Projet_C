//
// Created by shinobi1733 on 11/29/26.
//

#include "park.h"
#include <stdio.h>
#include <stdlib.h>

block create_block(char letter, int lines, int cols,int fvs, int favs, int fes, int faes) {
    block b;
    b.block_letter = letter;
    b.block_lines = lines;
    b.block_rows = cols;
    b.fvs = fvs;
    b.favs = favs;
    b.fes = fes;
    b.faes = faes;


    // 1. Allocate memory for array of row pointers (space*)
    b.espace = (space **)malloc(lines * sizeof(space *));

    // 2. Allocate memory for each row (array of space structs)
    for (int i = 0; i < lines; i++) {
        b.espace[i] = (space *)malloc(cols * sizeof(space));

        // 3. Initialize each individual space in the matrix
        for (int j = 0; j < cols; j++) {
            b.espace[i][j].row = i;
            b.espace[i][j].col = j;
            b.espace[i][j].space_type = USER_NORMAL;
            b.espace[i][j].space_state = USER_STANDARD;
            b.espace[i][j].voiture = NULL; // NULL means the spot is empty!
        }
    }

    return b;
}

void append_space(space *espace, vehicule *vehicle) {
    espace->voiture = vehicle;
}

void append_block(block *b, int line, int col, vehicule *v) {
    //append_space(&b->espace[line][col], v);
    if (v->user_state == b->espace[line][col].space_state && v->user_type == b->espace[line][col].space_type) {
        append_space(&b->espace[line][col], v);
    }else return;
}

ParkingManager create_parking_manager() {
    ParkingManager pm;
    pm.fvs=0;
    pm.favs=0;
    pm.fes=0;
    pm.faes=0;
    pm.num_blocks=0;
    pm.blocks=NULL;

    pm.vip_queue=queue_new();
    pm.visitor_queue=queue_new();
    pm.shedulers_queue=queue_new();
    return pm;

}


void free_block(block *b) {
    if (b == NULL || b->espace == NULL) return;
    //Free each row array first
    for (int i = 0; i < b->block_lines; i++) {
        free(b->espace[i]);
    }
    //Free the array of row pointers
    free(b->espace);
    b->espace = NULL;
}



//help

/* Find matching free space in matrix *//*
static space* find_and_occupy_space(ParkingManager *pm, UserType target_type, UserState target_state, vehicule *v) {
    for (int b = 0; b < pm->num_blocks; b++) {
        block *blk = &pm->blocks[b];
        for (int r = 0; r < blk->block_lines; r++) {
            for (int c = 0; c < blk->block_rows; c++) {
                space *sp = &blk->espace[r][c];
                if (sp->voiture == NULL && sp->space_type == target_type && sp->space_state == target_state) {
                    sp->voiture = v;
                    v->chosen_block_letter = blk->block_letter;
                    v->chosen_space = sp;
                    v->clock_in_date = time(NULL);
                    return sp;
                }
            }
        }
    }
    return NULL;
}

/* Dynamically convert a Visitor space to VIP *//*
static space* convert_and_occupy_space(ParkingManager *pm, UserType current_type, UserState target_state, UserType new_type, vehicule *v) {
    for (int b = 0; b < pm->num_blocks; b++) {
        block *blk = &pm->blocks[b];
        for (int r = 0; r < blk->block_lines; r++) {
            for (int c = 0; c < blk->block_rows; c++) {
                space *sp = &blk->espace[r][c];
                if (sp->voiture == NULL && sp->space_type == current_type && sp->space_state == target_state) {
                    sp->space_type = new_type;
                    sp->voiture = v;
                    v->chosen_block_letter = blk->block_letter;
                    v->chosen_space = sp;
                    v->clock_in_date = time(NULL);
                    return sp;
                }
            }
        }
    }
    return NULL;
}*/
