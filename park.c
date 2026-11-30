//
// Created by shinobi1733 on 11/29/26.
//

#include "park.h"
#include <stdio.h>
#include <stdlib.h>

block create_block(char letter, int lines, int cols) {
    block b;
    b.block_letter = letter;
    b.block_lines = lines;
    b.block_rows = cols;

    // 1. Allocate memory for array of row pointers (space*)
    b.espace = (space **)malloc(lines * sizeof(space *));

    // 2. Allocate memory for each row (array of space structs)
    for (int i = 0; i < lines; i++) {
        b.espace[i] = (space *)malloc(cols * sizeof(space));

        // 3. Initialize each individual space in the matrix
        for (int j = 0; j < cols; j++) {
            b.espace[i][j].row = i;
            b.espace[i][j].col = j;
            b.espace[i][j].space_type = SPACE_NORMAL;
            b.espace[i][j].user_type = USER_NORMAL;
            b.espace[i][j].voiture = NULL; // NULL means the spot is empty!
        }
    }

    return b;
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