idf_component_register(
    SRCS "src/epaper_display.c"
    INCLUDE_DIRS "include"
    REQUIRES epaper_panel esp_common
    PRIV_REQUIRES epd_gdem042f86 epd_gdeh037e01 freertos esp_timer heap log
)
