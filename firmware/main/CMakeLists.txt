idf_component_register(
    SRCS "main.c" "ui.c"
    INCLUDE_DIRS "."
    REQUIRES board lvgl__lvgl espressif__cjson esp_timer nvs_flash esp_driver_usb_serial_jtag
)

# The USB console's "is a host connected?" goes through main.c, which does not believe a millisecond of "no".
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=usb_serial_jtag_is_connected")
