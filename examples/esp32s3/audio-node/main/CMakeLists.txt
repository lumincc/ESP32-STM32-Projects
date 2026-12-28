idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES esp_wifi nvs_flash esp_netif esp_driver_i2s esp_driver_gpio lwip
                       INCLUDE_DIRS ".")
