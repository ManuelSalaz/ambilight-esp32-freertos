idf_component_register(
    SRCS "app_main.c"
         "sys_state.c"
         "rt_stats.c"
         "ddp.c"
         "wifi_sta.c"
         "led_output.c"
         "task_udp_rx.c"
         "task_led_refresh.c"
         "task_alert.c"
         "task_telemetry.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_wifi esp_netif esp_event nvs_flash esp_timer esp_driver_gpio esp_driver_rmt lwip
)
