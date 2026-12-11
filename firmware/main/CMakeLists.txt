file(GLOB HS_SOURCES "${CMAKE_CURRENT_LIST_DIR}/*.c")

idf_component_register(
    SRCS ${HS_SOURCES}
    INCLUDE_DIRS "."
    REQUIRES
        driver esp_driver_i2c esp_driver_i2s esp_driver_gpio esp_driver_sdspi
        fatfs sdmmc vfs nvs_flash esp_wifi esp_netif esp_event
        esp_http_client esp-tls esp_https_ota app_update esp_timer
        esp_app_format mbedtls lwip
)
