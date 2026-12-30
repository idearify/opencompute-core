cmake_minimum_required(VERSION 3.16)
project(occ_plugin_template LANGUAGES C)

add_library(occ_plugin_template SHARED plugin_template.c)
target_include_directories(occ_plugin_template PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../include")
set_target_properties(occ_plugin_template PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
