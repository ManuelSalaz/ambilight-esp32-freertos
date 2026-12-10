/*
 * led_output.h - Acceso a la tira WS2812 (recurso compartido).
 *
 * La tira es usada por dos tareas (led_refresh y alert), por lo que todo
 * acceso se serializa con `strip_mutex` (mutex con herencia de prioridad).
 * La señal de 800 kHz la genera el periférico RMT por hardware/DMA, así que
 * una preempción a mitad de trama no corrompe los colores.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "sys_state.h"
#include "rt_shared.h"

/* Debe llamarse desde el Core 1: la ISR del RMT queda en ese núcleo. */
void led_output_init(void);
bool led_output_ready(void);

/*
 * Dibuja el modo indicado y transmite a la tira.
 *   frame : último frame recibido (sólo para MODE_AMBILIGHT, puede ser NULL)
 *   now_us: tiempo actual (para animaciones del modo espera)
 *   wait  : máximo tiempo de espera por el mutex
 * Devuelve false si no se obtuvo el mutex a tiempo.
 */
bool led_output_show(sys_mode_t mode, const frame_t *frame, int64_t now_us, TickType_t wait);
