cmake_minimum_required(VERSION 3.22)

# Keeps the compiler's command lines below the length limit of Windows
if(CMAKE_GENERATOR MATCHES "^Ninja")
    set(CMAKE_NINJA_FORCE_RESPONSE_FILE TRUE CACHE INTERNAL "Use Ninja response files")
endif()

# The version appears on the start screen and in the settings
set(PROJECT_VER "1.23.0")
add_compile_definitions(FIRMWARE_VERSION="${PROJECT_VER}")

add_compile_options(-Wno-missing-field-initializers)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(stackchan-m5-tara)
