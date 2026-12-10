/*
 * task_led_refresh.c - Tarea periódica de refresco WS2812 (T = 20 ms, Core 1, prio 8).
 *
 * Usa xTaskDelayUntil() para una activación estrictamente periódica (el
 * instante de despertar se calcula desde la activación anterior, no desde
 * el final de la ejecución, por lo que no acumula deriva).
 *
 * Mide en cada ciclo (con esp_timer, resolución 1 µs):
 *   - periodo real y jitter de activación  |T_real - 20 ms|
 *   - tiempo de ejecución (C) y WCET observado
 *   - deadline miss: xTaskDelayUntil no tuvo que esperar (ciclo anterior
 *     sobrepasó el periodo) o C > D (D = T = 20 ms)
 *   - latencia extremo a extremo: frame recibido -> LEDs actualizados
 */
#include "rt_shared.h"
#include "rt_stats.h"
#include "sys_state.h"
#include "led_output.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "refresh";
static frame_t s_frame;     /* buffer de recepción desde la cola */

void task_led_refresh(void *arg)
{
    /* Inicializar la tira aquí para que la ISR del RMT quede en el Core 1 */
    led_output_init();

    const TickType_t period = pdMS_TO_TICKS(REFRESH_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();
    int64_t    t_prev    = 0;

    ESP_LOGI(TAG, "Periódica T=%d ms, prio %d, core %d",
             REFRESH_PERIOD_MS, uxTaskPriorityGet(NULL), xPortGetCoreID());

    for (;;) {
        BaseType_t delayed = xTaskDelayUntil(&last_wake, period);
        int64_t t_start = esp_timer_get_time();

        /* Toma el último frame si llegó uno nuevo (no bloqueante) */
        bool new_frame = (xQueueReceive(q_frame, &s_frame, 0) == pdTRUE);

        sys_mode_t mode = sys_state_get_mode();
        bool shown = led_output_show(mode, new_frame ? &s_frame : NULL, t_start,
                                     pdMS_TO_TICKS(REFRESH_PERIOD_MS / 2));

        int64_t t_end  = esp_timer_get_time();
        int64_t exec   = t_end - t_start;
        int64_t period_us = t_prev ? (t_start - t_prev) : REFRESH_PERIOD_US;
        t_prev = t_start;

        bool missed = (delayed == pdFALSE) || (exec > REFRESH_PERIOD_US) || !shown;
        rt_stats_refresh_sample(period_us, exec, missed);

        if (new_frame && mode == MODE_AMBILIGHT) {
            rt_stats_e2e_sample(t_end - s_frame.t_rx_us);
        }
    }
}
