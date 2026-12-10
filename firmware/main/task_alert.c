/*
 * task_alert.c - Tarea aperiódica de alerta / modo manual (Core 1, prio 10).
 *
 * Disparador: interrupción externa (flanco de bajada en el GPIO del pulsador).
 * La ISR es mínima: toma la marca de tiempo y notifica a la tarea
 * (vTaskNotifyGiveFromISR, el mecanismo más rápido de FreeRTOS, equivalente a
 * un semáforo binario). Al tener la mayor prioridad del Core 1, la tarea
 * desaloja (preempta) al refresco y responde de inmediato.
 *
 * Mide:
 *   - latencia de reacción  : ISR -> la tarea comienza a ejecutar
 *   - latencia de respuesta : ISR -> la tira ya muestra el nuevo estado
 */
#include "rt_shared.h"
#include "rt_stats.h"
#include "sys_state.h"
#include "led_output.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_attr.h"

static const char *TAG = "alert";
static volatile int64_t s_t_isr = 0;

static void IRAM_ATTR button_isr(void *arg)
{
    BaseType_t hp_woken = pdFALSE;
    s_t_isr = esp_timer_get_time();
    vTaskNotifyGiveFromISR(h_alert_task, &hp_woken);
    portYIELD_FROM_ISR(hp_woken);
}

static void button_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << CONFIG_RT_BUTTON_GPIO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    /* Instalado desde esta tarea -> la ISR se atiende en el Core 1 */
    ESP_ERROR_CHECK(gpio_install_isr_service(ESP_INTR_FLAG_IRAM));
    ESP_ERROR_CHECK(gpio_isr_handler_add(CONFIG_RT_BUTTON_GPIO, button_isr, NULL));
}

void task_alert(void *arg)
{
    button_init();
    ESP_LOGI(TAG, "Aperiódica (ISR GPIO %d), prio %d, core %d",
             CONFIG_RT_BUTTON_GPIO, uxTaskPriorityGet(NULL), xPortGetCoreID());

    int64_t last_accept = 0;

    for (;;) {
        /* Bloqueada hasta que la ISR la notifique */
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int64_t t_task = esp_timer_get_time();
        int64_t t_isr  = s_t_isr;

        /* Antirrebote por software */
        if (t_task - last_accept < (int64_t)CONFIG_RT_BUTTON_DEBOUNCE_MS * 1000) {
            continue;
        }
        last_accept = t_task;

        bool alert_on = sys_state_toggle_alert();
        sys_mode_t mode = sys_state_get_mode();

        /* Actualiza la tira inmediatamente, sin esperar al siguiente ciclo
         * de refresco. Comparte la tira con led_refresh -> mutex. */
        led_output_show(mode, NULL, t_task, pdMS_TO_TICKS(REFRESH_PERIOD_MS));
        int64_t t_done = esp_timer_get_time();

        int64_t react = t_task - t_isr;
        int64_t resp  = t_done - t_isr;
        rt_stats_button(react, resp);

        ESP_LOGI(TAG, "Pulsador -> %s | latencia reaccion = %lld us | respuesta (LEDs) = %lld us",
                 alert_on ? "ALERTA ON" : "ALERTA OFF", react, resp);
    }
}
