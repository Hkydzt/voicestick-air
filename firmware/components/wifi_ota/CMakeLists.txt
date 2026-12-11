idf_component_register(
    SRCS "wifi_ota.c"
    INCLUDE_DIRS "include"
    REQUIRES app_update esp_http_client mbedtls voice_ble esp_system
)
