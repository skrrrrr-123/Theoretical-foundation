idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_event esp_netif esp_system esp_wifi nvs_flash
)
