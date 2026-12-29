idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES esp_wifi esp_netif esp_event esp_timer esp_driver_i2s mbedtls nvs_flash
                       INCLUDE_DIRS ".")
