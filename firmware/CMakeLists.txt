cmake_minimum_required(VERSION 3.16)

# The GUITION JC1060P470 ships with two ESP32-P4 chip revisions, and an image for one does not start on the other.
# Pick with -DBOARD=v3 (newer boards, chip v3.x, the default) or -DBOARD=v1 (older boards, chip v1.x).
if(NOT DEFINED BOARD)
    set(BOARD v3)
endif()
set(SDKCONFIG_DEFAULTS "sdkconfig.base;sdkconfig.deskmixer;boards/${BOARD}.defaults")
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
add_compile_options(-Wno-ignored-qualifiers)
project(deskmixer)
