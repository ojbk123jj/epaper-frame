idf_component_register(SRCS "src/frame_service.c" INCLUDE_DIRS "include"
    REQUIRES esp_common epd_panel
    PRIV_REQUIRES epd_display app_config image_processing network_service modelscope_client freertos esp_timer heap log)
