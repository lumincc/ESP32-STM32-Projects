idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES esp_driver_uart esp_driver_gpio esp_netif esp_timer lwip nvs_flash
                       INCLUDE_DIRS ".")
