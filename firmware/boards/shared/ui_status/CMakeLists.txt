idf_component_register(
    SRCS
        "ui_status.c"
        "boot_logo.c"
        "fonts/ui_font_barlow_12.c"
        "fonts/ui_font_barlow_56.c"
        "fonts/ui_font_serif_24.c"
        "fonts/ui_font_serif_12.c"
        "fonts/ui_font_sans_10.c"
        "fonts/ui_font_sans_9.c"
        "fonts/ui_font_serif_24_cjk.c"
        "fonts/ui_font_sans_10_cjk.c"
        "fonts/ui_font_sans_12_cjk.c"
        "fonts/ui_font_sans_9_cjk.c"
    INCLUDE_DIRS "lcd_include"
    REQUIRES board_api esp_driver_spi esp_lcd
    PRIV_REQUIRES esp_driver_ledc esp_timer lvgl esp_lvgl_port
)

# The selected board supplies its panel constructor and wiring.
idf_component_add_link_dependency(FROM ui_status TO board)
