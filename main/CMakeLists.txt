idf_component_register(SRCS "main.c"
    PRIV_REQUIRES esp_driver_rmt esp_driver_gpio esp_driver_spi esp_driver_i2c esp_lcd esp_timer)
