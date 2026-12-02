idf_component_register(
    SRCS "main.c" "dev_console_esp.c" "alarm_service_esp.c"
    INCLUDE_DIRS "."
    REQUIRES alarm_core snooze_button ds3231 timekeeper display_ui audio app_config net web_api airplay
             console esp_driver_gpio esp_timer
)
