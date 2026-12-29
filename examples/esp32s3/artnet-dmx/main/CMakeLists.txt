idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES esp_driver_uart esp_wifi esp_netif esp_event esp_timer
                       INCLUDE_DIRS ".")
