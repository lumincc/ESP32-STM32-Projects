idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES console esp_driver_usb_serial_jtag esp_wifi esp_netif esp_event esp_timer
                       INCLUDE_DIRS ".")
