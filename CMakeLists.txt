cmake_minimum_required(VERSION 3.20)
project(Projet_C C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)

configure_file(parking_ui.ui parking_ui.ui COPYONLY)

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
        ui.c
        ui.h
        park.c
        park.h)

target_link_libraries(Projet_C PRIVATE PkgConfig::GTK4)
target_compile_definitions(Projet_C PRIVATE
        PARKING_UI_FILE="${CMAKE_CURRENT_BINARY_DIR}/parking_ui.ui")
