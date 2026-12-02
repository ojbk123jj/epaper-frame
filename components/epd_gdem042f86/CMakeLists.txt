idf_component_register(
    SRCS "src/epd_gdem042f86.c"
    INCLUDE_DIRS "include"
    REQUIRES epd_panel esp_common
    PRIV_REQUIRES esp_driver_spi esp_driver_gpio esp_timer freertos heap
)
