idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES app_update board voice_ble audio_pipeline button esp_driver_gpio esp_pm esp_timer cjson
             wifi_manager wifi_ota esp_wifi esp_netif esp_event nvs_flash lwip esp_http_client mbedtls
)

# LVGL's 64 KiB object pool lives in PSRAM; display/DMA buffers remain internal.
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
if(lvgl_lib)
    target_include_directories(${lvgl_lib} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_compile_definitions(${lvgl_lib} PRIVATE
        LV_MEM_POOL_INCLUDE="lvgl_mem_pool.h"
        LV_MEM_POOL_ALLOC=voicestick_lvgl_mem_alloc)
endif()
