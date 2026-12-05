cmake_minimum_required(VERSION 3.20)
project(Projet_C VERSION 2.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# ---- Core library: business logic, NO GTK (so it can be unit-tested) ----
add_library(parking_core STATIC
        park.c park.h
        storage.c storage.h
        vtype.c vtype.h
        queue.c queue.h
        stack.c stack.h
        list.c list.h
        tree.c tree.h
        bst.c bst.h)
target_include_directories(parking_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(parking_core PUBLIC m)      # ceil() lives in libm

# ---- GTK4 application ----
find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)

configure_file(parking_ui.ui parking_ui.ui COPYONLY)

# The customer web page assets are embedded in the executable as GResources.
pkg_get_variable(GLIB_COMPILE_RESOURCES gio-2.0 glib_compile_resources)
if(NOT GLIB_COMPILE_RESOURCES)
    find_program(GLIB_COMPILE_RESOURCES glib-compile-resources REQUIRED)
endif()
set(RES_C ${CMAKE_CURRENT_BINARY_DIR}/resources.c)
add_custom_command(
        OUTPUT ${RES_C}
        COMMAND ${GLIB_COMPILE_RESOURCES}
                --target=${RES_C}
                --sourcedir=${CMAKE_CURRENT_SOURCE_DIR}/web
                --generate-source ${CMAKE_CURRENT_SOURCE_DIR}/web/parking.gresource.xml
        DEPENDS web/parking.gresource.xml web/index.html web/styles.css web/app.js
        VERBATIM)

add_executable(Projet_C WIN32 main.c ui.c ui.h web.c web.h ${RES_C})
target_link_libraries(Projet_C PRIVATE parking_core PkgConfig::GTK4)
target_compile_definitions(Projet_C PRIVATE
        PARKING_UI_FILE="${CMAKE_CURRENT_BINARY_DIR}/parking_ui.ui")

install(TARGETS Projet_C RUNTIME DESTINATION bin)
install(FILES parking_ui.ui DESTINATION bin)
install(FILES smart-parking.desktop DESTINATION share/applications)

set(CPACK_PACKAGE_NAME "smart-parking")
set(CPACK_PACKAGE_VENDOR "Shinobi1733")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Smart Parking management application")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Shinobi1733")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
include(CPack)

# ---- Unit tests (no GTK needed): cmake --build . --target park_test && ctest ----
enable_testing()
add_executable(park_test tests/test_park.c)
target_link_libraries(park_test PRIVATE parking_core)
add_test(NAME park_rules COMMAND park_test)

# Exercise the customer subscription endpoint without starting the HTTP listener.
add_executable(web_subscription_test tests/test_web_subscription.c)
target_link_libraries(web_subscription_test PRIVATE parking_core PkgConfig::GTK4)
add_test(NAME web_subscription_payment COMMAND web_subscription_test)
