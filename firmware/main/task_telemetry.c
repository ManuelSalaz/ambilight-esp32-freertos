/*
 * task_telemetry.c - Tarea periódica de telemetría (T = 1 s, Core 1, prio 2).
 *
 * Prioridad más baja (Rate Monotonic: mayor periodo). Imprime por el puerto
 * serie los indicadores de tiempo real y, cada 10 s, la tabla de tareas y las
 * estadísticas de uso de CPU de FreeRTOS.
 */
#include "rt_shared.h"
#include "rt_stats.h"
#include "sys_state.h"
#include "esp_timer.h"
#include "wifi_sta.h"
#include <stdio.h>
#include <inttypes.h>

static char s_buf[2048];

static void print_rtos_tables(void)
{
    printf("\n------------- vTaskList (Nombre  Estado  Prio  PilaLibre  Num  Core) -------------\n");
    vTaskList(s_buf);
    printf("%s", s_buf);
    printf("------------- vTaskGetRunTimeStats (Nombre  Tiempo[us]  %%CPU) -------------------\n");
    vTaskGetRunTimeStats(s_buf);
    printf("%s", s_buf);
    printf("-----------------------------------------------------------------------------------\n\n");
}

void task_telemetry(void *arg)
{
    const TickType_t period = pdMS_TO_TICKS(TELEMETRY_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();
    uint32_t   cycle = 0;
    rt_stats_t st;

    for (;;) {
        xTaskDelayUntil(&last_wake, period);
        rt_stats_snapshot(&st);

        float win_s    = TELEMETRY_PERIOD_MS / 1000.0f;
        float fps_led  = st.refresh_count / win_s;
        float fps_rx   = st.rx_frames / win_s;
        int64_t p_avg  = st.refresh_count ? st.period_sum_us / st.refresh_count : 0;
        int64_t j_avg  = st.refresh_count ? st.jitter_sum_us / st.refresh_count : 0;
        int64_t e2e    = st.e2e_count ? st.e2e_sum_us / st.e2e_count : 0;
        uint64_t total = st.total_rx_frames + st.total_lost_frames;
        float loss_pct = total ? (100.0f * st.total_lost_frames / total) : 0.0f;

        printf("[t=%7.1fs] IP=%s (%s.local) modo=%-9s | LED %.1f Hz  T[min/avg/max]=%lld/%lld/%lld us  "
               "jitter[avg/max]=%lld/%lld us  C_max=%lld us  WCET=%lld us  misses=%" PRIu32 "\n",
               esp_timer_get_time() / 1e6, wifi_sta_ip(), CONFIG_RT_HOSTNAME, sys_mode_name(sys_state_get_mode()),
               fps_led,
               st.refresh_count ? st.period_min_us : 0LL, p_avg, st.period_max_us,
               j_avg, st.jitter_max_us, st.exec_max_us, st.wcet_us, st.deadline_misses);

        printf("             RX %.1f fps  %" PRIu32 " pkt/s | total frames=%" PRIu64
               " perdidos=%" PRIu64 " (%.2f%%) invalidos=%" PRIu64
               " | latencia rx->LED=%lld us | boton: n=%" PRIu32 " ult=%lld us max=%lld us\n",
               fps_rx, st.rx_packets, st.total_rx_frames, st.total_lost_frames, loss_pct,
               st.total_bad_packets, e2e, st.button_events, st.btn_resp_last_us, st.btn_resp_max_us);

        if (++cycle % 10 == 0) {
            print_rtos_tables();
        }
    }
}
