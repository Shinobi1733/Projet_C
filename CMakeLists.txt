cmake_minimum_required(VERSION 3.20)
project(Projet_C C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(Projet_C
        main.c
        stack.c
        stack.h
        queue.c
        queue.h
        list.c
        list.h
        tree.c
        tree.h
        bst.c
        bst.h
)