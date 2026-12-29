idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES console esp_driver_usb_serial_jtag esp_driver_uart esp_driver_gpio
                       INCLUDE_DIRS ".")
