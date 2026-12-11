/* Desk Mixer V1 firmware: a touchscreen for the PC's sound, linked by USB.
 *
 * The PC program (pc/, `deskmixer`) owns the sound. It sends the state as one JSON line, the panel draws it and
 * sends back what the user touched. The protocol is in notes/v1-protocol.md. */
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "cJSON.h"
#include "bsp/esp-bsp.h"
#include "ui.h"

#define RX_LINE_MAX 8192
#define OUT_MAX 192

static const char *TAG = "deskmixer";
static QueueHandle_t s_out;
static volatile int64_t s_last_rx_us;

/* ESP-IDF drops a console write while its USB monitor says no PC is connected, and the monitor sometimes says so for
 * a millisecond while one is. Only believe "not connected" once it has lasted a few looks (from Tessera's main.cpp).
 * main/CMakeLists.txt routes the driver's question here with --wrap. */
bool __real_usb_serial_jtag_is_connected(void);
bool __wrap_usb_serial_jtag_is_connected(void)
{
    static volatile bool gone;
    if (__real_usb_serial_jtag_is_connected()) {
        gone = false;
        return true;
    }
    if (gone) return false;
    for (int i = 0; i < 16; ++i) {
        esp_rom_delay_us(250);
        if (__real_usb_serial_jtag_is_connected()) return true;
    }
    gone = true;
    return false;
}

void link_send(const char *json)
{
    char line[OUT_MAX];
    if (strlen(json) >= sizeof(line)) return;
    strcpy(line, json);
    xQueueSend(s_out, line, 0);  /* a full queue means no PC is reading: dropping is fine */
}

bool link_connected(void)
{
    return s_last_rx_us && esp_timer_get_time() - s_last_rx_us < 5 * 1000 * 1000;
}

static void send_hello(void)
{
    link_send("{\"t\":\"hello\",\"proto\":1,\"board\":\"deskmixer-v1\"}");
}

static void handle_line(char *line)
{
    if (line[0] != '{') return;
    cJSON *msg = cJSON_Parse(line);
    if (!msg) return;
    s_last_rx_us = esp_timer_get_time();
    const cJSON *type = cJSON_GetObjectItem(msg, "t");
    if (cJSON_IsString(type)) {
        if (!strcmp(type->valuestring, "hello")) {
            send_hello();
        } else if (!strcmp(type->valuestring, "state") && bsp_display_lock(200)) {
            ui_apply_state(msg);
            bsp_display_unlock();
        }
    }
    cJSON_Delete(msg);
}

static void reader_task(void *arg)
{
    static char line[RX_LINE_MAX];
    size_t len = 0;
    bool overflow = false;
    uint8_t chunk[512];
    while (true) {
        int n = usb_serial_jtag_read_bytes(chunk, sizeof(chunk), pdMS_TO_TICKS(20));
        for (int i = 0; i < n; ++i) {
            if (chunk[i] == '\n') {
                line[len] = 0;
                if (!overflow) handle_line(line);
                len = 0;
                overflow = false;
            } else if (chunk[i] != '\r') {
                if (len < RX_LINE_MAX - 1) line[len++] = (char)chunk[i];
                else overflow = true;  /* too long: drop the whole line */
            }
        }
    }
}

static void writer_task(void *arg)
{
    char line[OUT_MAX];
    while (true) {
        if (xQueueReceive(s_out, line, portMAX_DELAY) == pdTRUE) {
            printf("%s\n", line);
            fflush(stdout);
        }
    }
}

void app_main(void)
{
    heap_caps_malloc_extmem_enable(16);

    usb_serial_jtag_driver_config_t usb = {.rx_buffer_size = 8192, .tx_buffer_size = 4096};
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
    usb_serial_jtag_vfs_use_driver();
    s_out = xQueueCreate(16, OUT_MAX);

    esp_err_t nvs = nvs_flash_init();
    if (nvs == ESP_ERR_NVS_NO_FREE_PAGES || nvs == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    bsp_display_cfg_t cfg = {
        .lvgl_port_cfg = ESP_LVGL_PORT_INIT_CONFIG(),
        .buffer_size = BSP_LCD_H_RES * 120,
        .double_buffer = true,
        .flags = {.buff_dma = false, .buff_spiram = true, .sw_rotate = true},
    };
    cfg.lvgl_port_cfg.task_affinity = 0;
    cfg.lvgl_port_cfg.task_stack = 32768;
    cfg.lvgl_port_cfg.task_stack_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    lv_display_t *display = bsp_display_start_with_config(&cfg);
    if (!display) {
        ESP_LOGE(TAG, "Display init failed; restarting");
        vTaskDelay(pdMS_TO_TICKS(2000));
        esp_restart();
    }
    if (bsp_display_lock(1000)) {
        ui_init();
        lv_refr_now(NULL);
        bsp_display_unlock();
    }
    bsp_display_brightness_set(100);  /* the board starts with the backlight off */

    xTaskCreatePinnedToCore(writer_task, "link_tx", 4096, NULL, 2, NULL, 1);
    xTaskCreatePinnedToCore(reader_task, "link_rx", 8192, NULL, 2, NULL, 1);
    send_hello();
}
