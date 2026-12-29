idf_component_register(SRCS "main.c" PRIV_REQUIRES esp_driver_spi esp_driver_uart esp_eth esp_netif esp_event esp_timer nvs_flash INCLUDE_DIRS ".")
