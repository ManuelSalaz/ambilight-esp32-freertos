/*
 * task_udp_rx.c - Tarea de recepción DDP/UDP (por evento, Core 0, prio 5).
 *
 * Se bloquea en recvfrom() hasta que llega un datagrama de HyperHDR.
 * Ensambla el frame según el offset de cada paquete y, cuando llega el
 * paquete con bandera PUSH, publica el frame con xQueueOverwrite() sobre una
 * cola de tamaño 1: el consumidor siempre ve el ÚLTIMO frame, nunca uno viejo.
 * Además reinicia el software timer de timeout (watchdog de datos).
 */
#include "rt_shared.h"
#include "rt_stats.h"
#include "sys_state.h"
#include "ddp.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "lwip/sockets.h"
#include <string.h>

static const char *TAG = "udp_rx";

static uint8_t s_pkt[1500];      /* MTU Ethernet/Wi-Fi                      */
static frame_t s_asm;            /* frame en ensamblaje                     */

static int open_socket(void)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) return -1;

    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons(CONFIG_RT_DDP_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(sock);
        return -1;
    }
    /* Timeout de 1 s para poder detectar caída de la red y reabrir */
    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    return sock;
}

void task_udp_rx(void *arg)
{
    uint8_t  last_push_seq = 0;
    int64_t  t_last_frame  = 0;
    size_t   frame_bytes   = 0;   /* bytes válidos del frame en ensamblaje */
    int      sock          = -1;

    memset(&s_asm, 0, sizeof(s_asm));

    for (;;) {
        /* Esperar a tener red (evento) */
        xEventGroupWaitBits(net_events, NET_EVT_WIFI_CONNECTED, pdFALSE, pdTRUE, portMAX_DELAY);

        if (sock < 0) {
            sock = open_socket();
            if (sock < 0) {
                ESP_LOGE(TAG, "No se pudo abrir el socket UDP");
                vTaskDelay(pdMS_TO_TICKS(500));
                continue;
            }
            ESP_LOGI(TAG, "Escuchando DDP en UDP:%d (core %d)", CONFIG_RT_DDP_PORT, xPortGetCoreID());
        }

        int n = recvfrom(sock, s_pkt, sizeof(s_pkt), 0, NULL, NULL);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) continue;   /* timeout */
            ESP_LOGW(TAG, "recvfrom errno %d, reabriendo socket", errno);
            close(sock);
            sock = -1;
            continue;
        }

        ddp_packet_t p;
        bool ok = ddp_parse(s_pkt, (size_t)n, &p);
        rt_stats_rx_packet(ok);
        if (!ok) continue;

        size_t copied = ddp_copy_into(&p, s_asm.rgb, sizeof(s_asm.rgb));
        size_t end    = p.offset + copied;
        if (end > frame_bytes) frame_bytes = end;

        if (p.push) {
            /* Frame completo -> publicar */
            int64_t now = esp_timer_get_time();
            /* Tras un timeout (emisor reiniciado) la secuencia empieza de
             * nuevo: no se cuentan como perdidos los frames del hueco. */
            bool resync = (now - t_last_frame) > (int64_t)UDP_TIMEOUT_MS * 1000;
            uint32_t lost = resync ? 0 : ddp_seq_gap(last_push_seq, p.seq);
            last_push_seq = p.seq;
            t_last_frame  = now;

            s_asm.num_leds = (uint16_t)(frame_bytes / 3);
            s_asm.t_rx_us  = now;
            frame_bytes    = 0;

            xQueueOverwrite(q_frame, &s_asm);     /* nunca bloquea          */
            xTimerReset(t_udp_timeout, 0);        /* re-arma watchdog 2 s   */
            sys_state_set_link(true);
            rt_stats_rx_frame(lost);
        }
    }
}
