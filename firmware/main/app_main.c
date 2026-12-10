/*
 * Proyecto Final - Sistemas de Tiempo Real 2026-2 - Universidad de Antioquia
 * Sistema Ambilight inalámbrico en tiempo real: ESP32 + FreeRTOS + WS2812,
 * con HyperHDR (protocolo DDP sobre UDP) como fuente de colores.
 *
 * app_main crea los objetos del RTOS y las cuatro tareas fijadas a núcleo.
 */
#include "rt_shared.h"
#include "rt_stats.h"
#include "sys_state.h"
#include "wifi_sta.h"
#include "nvs_flash.h"
#include "esp_log.h"

static const char *TAG = "main";

QueueHandle_t      q_frame;
SemaphoreHandle_t  strip_mutex;
TimerHandle_t      t_udp_timeout;
EventGroupHandle_t net_events;
TaskHandle_t       h_alert_task;

/* Callback del software timer (corre en la tarea daemon de timers):
 * si en UDP_TIMEOUT_MS no llegó ningún frame, pasar a modo espera. */
static void udp_timeout_cb(TimerHandle_t t)
{
    sys_state_set_link(false);
    ESP_LOGW(TAG, "Timeout: %d ms sin datos DDP -> STANDBY", UDP_TIMEOUT_MS);
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    rt_stats_init();

    /* ---- Objetos del RTOS ---- */
    q_frame       = xQueueCreate(1, sizeof(frame_t));      /* tamaño 1 -> xQueueOverwrite */
    strip_mutex   = xSemaphoreCreateMutex();               /* con herencia de prioridad   */
    net_events    = xEventGroupCreate();
    t_udp_timeout = xTimerCreate("udp_to", pdMS_TO_TICKS(UDP_TIMEOUT_MS),
                                 pdFALSE /* one-shot */, NULL, udp_timeout_cb);
    configASSERT(q_frame && strip_mutex && net_events && t_udp_timeout);

    /* ---- Tareas (orden: primero las de Core 1) ---- */
    xTaskCreatePinnedToCore(task_alert,       "alert",     STACK_ALERT,       NULL, PRIO_ALERT,       &h_alert_task, CORE_CTRL);
    xTaskCreatePinnedToCore(task_led_refresh, "led_refr",  STACK_LED_REFRESH, NULL, PRIO_LED_REFRESH, NULL,          CORE_CTRL);
    xTaskCreatePinnedToCore(task_telemetry,   "telemetry", STACK_TELEMETRY,   NULL, PRIO_TELEMETRY,   NULL,          CORE_CTRL);
    xTaskCreatePinnedToCore(task_udp_rx,      "udp_rx",    STACK_UDP_RX,      NULL, PRIO_UDP_RX,      NULL,          CORE_NET);

    ESP_LOGI(TAG, "LEDs=%d  T_refresh=%d ms  T_telemetry=%d ms  timeout=%d ms  tick=%d Hz",
             NUM_LEDS, REFRESH_PERIOD_MS, TELEMETRY_PERIOD_MS, UDP_TIMEOUT_MS, configTICK_RATE_HZ);

    /* Red (Core 0) */
    wifi_sta_start();
}
