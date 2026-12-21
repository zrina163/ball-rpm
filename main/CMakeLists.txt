set(reqs esp_wifi esp_netif esp_event nvs_flash lwip bt esp_driver_gpio esp_driver_ledc)

idf_component_register(SRCS "motors.c" "calculate_motor_commands.c" "ask_server.c" "wifi.c" "bluetooth.c" "imu.c" "motors.c"
                       INCLUDE_DIRS "."
                       REQUIRES ${reqs})
