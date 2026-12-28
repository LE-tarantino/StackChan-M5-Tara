# SPDX-FileCopyrightText: 2026 LE-Tarantino
# SPDX-License-Identifier: MIT

# Tests on a PC, without a device and without ESP-IDF:
#   cmake -S tests -B build/tests && cmake --build build/tests -j && ctest --test-dir build/tests --output-on-failure
cmake_minimum_required(VERSION 3.22)
project(stackchan-m5-tara-tests C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()
option(SANITIZE "Find memory errors and undefined behaviour while testing" ON)

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(TARA "${ROOT}/main/tara")
include(FetchContent)
enable_testing()

# The same versions as in dependencies.lock. After a build of the firmware they are already there.
set(LVGL_DIR "${ROOT}/managed_components/lvgl__lvgl")
if(NOT EXISTS "${LVGL_DIR}/lvgl.h")
    FetchContent_Declare(lvgl_source URL https://github.com/lvgl/lvgl/archive/refs/tags/v9.5.0.tar.gz SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(lvgl_source)
    set(LVGL_DIR "${lvgl_source_SOURCE_DIR}")
endif()
file(GLOB_RECURSE LVGL_SOURCES "${LVGL_DIR}/src/*.c")
add_library(lvgl STATIC ${LVGL_SOURCES})
target_include_directories(lvgl SYSTEM PUBLIC "${LVGL_DIR}" "${LVGL_DIR}/src" PUBLIC ui)
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE)
target_compile_options(lvgl PRIVATE -w -O1)

function(add_program name)
    add_executable(${name} ${ARGN})
    target_include_directories(${name} PRIVATE "${ROOT}/main" "${TARA}" "${ROOT}/main/hal")
    target_include_directories(${name} SYSTEM PRIVATE "${ROOT}/components/ArduinoJson/src")
    target_compile_options(${name} PRIVATE -O1 -g $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wno-missing-field-initializers -Wno-maybe-uninitialized>)
    target_link_libraries(${name} PRIVATE pthread)
    if(SANITIZE)
        target_compile_options(${name} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=undefined)
        target_link_options(${name} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

# The views, in every combination that matters: language 0 German, 1 English, 2 French, 3 Spanish, 4 and 5 Portuguese
file(GLOB UI_SOURCES CONFIGURE_DEPENDS "${TARA}/ui/fonts/*.c" "${TARA}/ui/*.c" "${TARA}/ui/*.cpp" "${TARA}/settings/*.cpp"
    "${TARA}/home/home_view.cpp" "${TARA}/home/home_areas.cpp" "${TARA}/home/home_pages.cpp" "${TARA}/notes/notes.cpp" "${TARA}/notes/notes_view.cpp"
    "${TARA}/printer/*.cpp" "${TARA}/camera/camera_view.cpp" "${TARA}/camera/picture.cpp" "${TARA}/core/clock.cpp" "${TARA}/core/config_common.cpp" "${TARA}/core/texts.cpp")
list(REMOVE_ITEM UI_SOURCES "${TARA}/printer/moonraker.cpp")
add_program(ui_test ui/ui_test.cpp ${UI_SOURCES})
target_link_libraries(ui_test PRIVATE lvgl m)
foreach(variant "0;1" "1;0" "4;0" "5;1")
    list(GET variant 0 language)
    list(GET variant 1 dark)
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/ui_${language}_${dark}")
    file(MAKE_DIRECTORY "${folder}/out")
    add_test(NAME ui_${language}_${dark} COMMAND ui_test "${CMAKE_CURRENT_SOURCE_DIR}/ui/cube.png" ${language} ${dark}
        WORKING_DIRECTORY "${folder}")
endforeach()

add_program(assistant_test assistant/assistant_test.cpp "${TARA}/ai/chatgpt.cpp"
    "${TARA}/ai/tools.cpp" "${TARA}/ai/web_search.cpp" "${TARA}/ai/faces.cpp" "${TARA}/core/config_common.cpp" "${TARA}/core/texts.cpp")
target_include_directories(assistant_test BEFORE PRIVATE assistant/stub)
add_test(NAME assistant COMMAND assistant_test)

find_library(MBEDCRYPTO mbedcrypto)
if(MBEDCRYPTO)
    add_program(storage_test storage/storage_test.cpp "${TARA}/core/secrets_device.cpp" "${TARA}/core/pbkdf2.cpp"
        "${TARA}/core/config_device.cpp" "${TARA}/core/config_common.cpp" "${TARA}/core/texts.cpp"
        "${TARA}/device/wlan_store.cpp")
    target_include_directories(storage_test BEFORE PRIVATE storage/stub)
    target_link_libraries(storage_test PRIVATE ${MBEDCRYPTO})
    add_test(NAME storage COMMAND storage_test)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME hashes COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/storage/check_hashes.py"
        $<TARGET_FILE:storage_test>)
else()
    message(WARNING "The tests of the encrypted storage need mbed TLS (Debian and Ubuntu: libmbedtls-dev)")
endif()

add_program(leds_servo_battery_test logic/leds_servo_battery_test.cpp)
target_include_directories(leds_servo_battery_test PRIVATE "${TARA}/device")
add_test(NAME leds_servo_battery COMMAND leds_servo_battery_test)

add_program(printer_test printer/printer_test.cpp "${TARA}/printer/printer_layout.cpp" "${TARA}/printer/moonraker_parse.cpp")
add_test(NAME printer COMMAND printer_test "${CMAKE_CURRENT_SOURCE_DIR}/printer/samples")

add_program(setup_settings_test logic/setup_settings_test.cpp "${TARA}/device/setup_settings.cpp"
    "${TARA}/core/config_common.cpp" "${TARA}/core/texts.cpp")
add_test(NAME setup_settings COMMAND setup_settings_test)

# Effects, sizes and names of the photos
add_program(picture_test logic/picture_test.cpp "${TARA}/camera/picture.cpp")
add_test(NAME picture COMMAND picture_test)

add_program(notes_test logic/notes_test.cpp "${TARA}/core/texts.cpp")
add_test(NAME notes COMMAND notes_test)

add_program(faces_test logic/faces_test.cpp "${TARA}/ai/faces.cpp")
add_test(NAME faces COMMAND faces_test)

add_program(head_gesture_test logic/head_gesture_test.cpp)
add_test(NAME head_gesture COMMAND head_gesture_test)

add_program(conversation_test logic/conversation_test.cpp "${TARA}/ai/conversation.cpp")
add_test(NAME conversation COMMAND conversation_test)

add_program(web_socket_test logic/web_socket_test.cpp "${TARA}/net/ws_protocol.cpp")
add_test(NAME web_socket COMMAND web_socket_test)

add_program(audio_test logic/audio_test.cpp "${TARA}/audio/playback.cpp" "${TARA}/audio/ogg.cpp")
add_test(NAME audio COMMAND audio_test "${ROOT}/main/assets/sfx")

add_program(tools_test logic/tools_test.cpp "${TARA}/ai/tools.cpp")
add_test(NAME tools COMMAND tools_test)

# Counts every memory block itself, so without the sanitizers
set(SANITIZE OFF)
add_program(device_list_test device_list/device_list_test.cpp "${TARA}/home/home_areas.cpp")
target_include_directories(device_list_test BEFORE PRIVATE device_list/stub)
add_test(NAME device_list COMMAND device_list_test)

set_tests_properties(assistant ui_0_1 ui_1_0 PROPERTIES TIMEOUT 600)
set_property(TEST assistant ui_0_1 ui_1_0 storage APPEND PROPERTY ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
