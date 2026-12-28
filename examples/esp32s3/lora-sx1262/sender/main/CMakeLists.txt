idf_component_register(SRCS "main.c" "sx1262.c"
                       PRIV_REQUIRES driver esp_timer
                       INCLUDE_DIRS ".")
