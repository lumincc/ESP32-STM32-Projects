idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES console esp_driver_usb_serial_jtag usb fatfs sdmmc esp_driver_sdmmc
                       INCLUDE_DIRS ".")
