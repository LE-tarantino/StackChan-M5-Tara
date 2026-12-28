# New and removed files are noticed without a new configure run. ESP-IDF also reads this file as a script,
# where CMake does not allow that.
set(WATCH CONFIGURE_DEPENDS)
if(CMAKE_BUILD_EARLY_EXPANSION)
    set(WATCH)
endif()
file(GLOB_RECURSE SOURCES ${WATCH}
    "*.c" "*.cc" "*.cpp"
)

file(GLOB SOUNDS ${WATCH} "assets/sfx/*.ogg")

idf_component_register(
    SRCS ${SOURCES}
    EMBED_FILES ${SOUNDS} tara/device/setup_page.html
    INCLUDE_DIRS "." "tara"
    WHOLE_ARCHIVE
    PRIV_REQUIRES
        ArduinoJson
        app_update
        bootloader_support
        esp-tls
        esp_app_format
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_i2s
        esp_driver_ledc
        esp_driver_sdspi
        esp_driver_spi
        esp_driver_uart
        esp_http_client
        esp_http_server
        esp_netif
        esp_partition
        esp_pm
        esp_psram
        esp_timer
        esp_wifi
        fatfs
        mbedtls
        mooncake_log
        nvs_flash
        sdmmc
        smooth_ui_toolkit
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_23)

# Partition "assets": the models of the two wake words and the text font. It is written along with the application.
idf_build_get_property(python PYTHON)
idf_component_get_property(ESP_SR_DIR espressif__esp-sr COMPONENT_DIR)
idf_component_get_property(FONTS_DIR 78__xiaozhi-fonts COMPONENT_DIR)
partition_table_get_partition_info(RESOURCES_LIMIT "--partition-name assets" "size")
set(RESOURCES "${CMAKE_BINARY_DIR}/resources.bin")
set(PACK "${CMAKE_CURRENT_SOURCE_DIR}/tara/tools/pack_resources.py")
set(TEXT_FONT "${FONTS_DIR}/cbin/font_noto_sans_common_20_4.bin")
set(WAKENET "${ESP_SR_DIR}/model/wakenet_model")
add_custom_command(
    OUTPUT ${RESOURCES}
    COMMAND ${python} ${PACK} --output ${RESOURCES} --limit ${RESOURCES_LIMIT} --font ${TEXT_FONT}
        --models ${WAKENET}/wn9_computer_tts ${WAKENET}/wn9l_histackchan_tts3
    DEPENDS ${PACK} ${TEXT_FONT}
    COMMENT "Packing the wake words and the font"
    VERBATIM
)
add_custom_target(resources ALL DEPENDS ${RESOURCES})
esptool_py_flash_to_partition(flash "assets" "${RESOURCES}")
