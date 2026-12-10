/*
 * rt_stats.h - Medición de requisitos de tiempo (deadline, jitter, latencias).
 *
 * Base de tiempo: esp_timer_get_time() -> contador hardware de 64 bits con
 * resolución de 1 µs (es el "reloj de tiempo real" del sistema).
 *
 * Las muestras se generan en tareas de ambos núcleos, por lo que la
 * estructura se protege con un spinlock (portMUX).
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    /* --- Tarea periódica de refresco (ventana actual) --- */
    uint32_t refresh_count;        /* activaciones en la ventana            */
    int64_t  period_min_us;        /* periodo real mínimo medido            */
    int64_t  period_max_us;        /* periodo real máximo medido            */
    int64_t  period_sum_us;
    int64_t  jitter_max_us;        /* max |periodo_real - T|                */
    int64_t  jitter_sum_us;
    int64_t  exec_max_us;          /* tiempo de ejecución máx. (ventana)    */
    int64_t  e2e_sum_us;           /* latencia rx->LEDs (ventana)           */
    uint32_t e2e_count;

    /* --- Recepción DDP (ventana actual) --- */
    uint32_t rx_packets;
    uint32_t rx_frames;

    /* --- Acumulados desde el arranque --- */
    uint64_t total_refresh;
    uint64_t total_rx_packets;
    uint64_t total_rx_frames;
    uint64_t total_lost_frames;    /* huecos en la secuencia DDP            */
    uint64_t total_bad_packets;    /* paquetes DDP inválidos                */
    uint32_t deadline_misses;      /* refresco terminó tras t_release + T   */
    int64_t  wcet_us;              /* WCET observado de la tarea refresco   */

    /* --- Evento aperiódico (pulsador) --- */
    uint32_t button_events;
    int64_t  btn_react_last_us;    /* ISR -> inicio de la tarea alert       */
    int64_t  btn_resp_last_us;     /* ISR -> tira actualizada               */
    int64_t  btn_resp_max_us;
} rt_stats_t;

void rt_stats_init(void);
void rt_stats_refresh_sample(int64_t period_us, int64_t exec_us, bool missed);
void rt_stats_e2e_sample(int64_t latency_us);
void rt_stats_rx_packet(bool valid);
void rt_stats_rx_frame(uint32_t lost_frames);
void rt_stats_button(int64_t react_us, int64_t resp_us);

/* Copia la estructura y reinicia los campos de ventana (atómico). */
void rt_stats_snapshot(rt_stats_t *out);
