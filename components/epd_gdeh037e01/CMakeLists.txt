idf_component_register(
    SRCS "src/epd_gdeh037e01.c"
    INCLUDE_DIRS "include"
    REQUIRES epaper_panel esp_common
    PRIV_REQUIRES esp_driver_gpio esp_driver_spi esp_timer freertos log
)
