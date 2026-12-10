/*
 * rt_shared.h - Definiciones comunes del sistema de Tiempo Real.
 *
 * Tabla de tareas (ver propuesta, Tabla 1):
 *
 *   Tarea          Tipo        Prioridad  Core  Disparador
 *   ------------   ----------  ---------  ----  ------------------------------
 *   alert          Aperiódica  10 (máx)   1     ISR del pulsador (GPIO)
 *   led_refresh    Periódica    8         1     vTaskDelayUntil, T = 20 ms
 *   udp_rx         Por evento   5         0     Llegada de paquete DDP (UDP)
 *   telemetry      Periódica    2         1     vTaskDelayUntil, T = 1000 ms
 *
 * Política: scheduler preemptivo de prioridades fijas de FreeRTOS.
 * Las periódicas siguen Rate Monotonic (menor periodo -> mayor prioridad)
 * y el evento crítico (botón) tiene la máxima prioridad.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/timers.h"
#include "freertos/event_groups.h"
#include "sdkconfig.h"

/* ---------------- Parámetros del sistema (menuconfig) ---------------- */
#define NUM_LEDS            CONFIG_RT_NUM_LEDS
#define REFRESH_PERIOD_MS   CONFIG_RT_REFRESH_PERIOD_MS
#define REFRESH_PERIOD_US   ((int64_t)CONFIG_RT_REFRESH_PERIOD_MS * 1000)
#define TELEMETRY_PERIOD_MS CONFIG_RT_TELEMETRY_PERIOD_MS
#define UDP_TIMEOUT_MS      CONFIG_RT_UDP_TIMEOUT_MS

/* ---------------- Prioridades ---------------- */
#define PRIO_ALERT        10
#define PRIO_LED_REFRESH   8
#define PRIO_UDP_RX        5
#define PRIO_TELEMETRY     2

/* ---------------- Afinidad de núcleo ---------------- */
#define CORE_NET   0   /* Wi-Fi, lwIP, recepción UDP, timer daemon   */
#define CORE_CTRL  1   /* Refresco de LEDs, alerta, telemetría       */

/* ---------------- Tamaños de pila ---------------- */
#define STACK_ALERT        3072
#define STACK_LED_REFRESH  4096
#define STACK_UDP_RX       4096
#define STACK_TELEMETRY    4096

/* ---------------- Frame de colores ---------------- */
typedef struct {
    uint8_t  rgb[NUM_LEDS * 3];   /* R,G,B por LED (orden de HyperHDR)   */
    uint16_t num_leds;            /* LEDs realmente recibidos            */
    int64_t  t_rx_us;             /* instante en que se completó (push)  */
} frame_t;

/* ---------------- Objetos del RTOS compartidos ---------------- */
extern QueueHandle_t      q_frame;      /* cola tamaño 1 + xQueueOverwrite  */
extern SemaphoreHandle_t  strip_mutex;  /* exclusión mutua sobre la tira    */
extern TimerHandle_t      t_udp_timeout;/* software timer one-shot (2 s)    */
extern EventGroupHandle_t net_events;   /* bit WIFI_CONNECTED               */
extern TaskHandle_t       h_alert_task; /* destino de la notificación ISR   */

#define NET_EVT_WIFI_CONNECTED  BIT0

/* ---------------- Funciones de creación de tareas ---------------- */
void task_udp_rx(void *arg);
void task_led_refresh(void *arg);
void task_alert(void *arg);
void task_telemetry(void *arg);
