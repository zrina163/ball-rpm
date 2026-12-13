cmake_minimum_required(VERSION 3.16)
project(Generiranje_putanje C)

set(CMAKE_C_STANDARD 11)

add_compile_options(-Wall -Wextra)

find_package(cJSON REQUIRED)

add_library(Antipodal_loop
        ask_server.c
        ask_server.h
)

target_link_libraries(Antipodal_loop PRIVATE cjson)

add_executable(Naredbe_motora
        calculate_motor_commands.c
        calculate_motor_commands.h
)

target_link_libraries(Naredbe_motora PRIVATE Antipodal_loop)