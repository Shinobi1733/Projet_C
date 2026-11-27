cmake_minimum_required(VERSION 4.4)
project(Projet_C C)

set(CMAKE_C_STANDARD 11)

add_executable(Projet_C main.c
        stack.c
        stack.h
        queue.c
        queue.h)
