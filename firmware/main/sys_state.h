/*
 * sys_state.h - Estado global del sistema (modo de operación).
 *
 * El estado lo escriben varios contextos concurrentes (callback del timer,
 * tarea de alerta, eventos de Wi-Fi, recepción UDP) en ambos núcleos, por lo
 * que se protege con un spinlock (portMUX) — sección crítica muy corta.
 */
#pragma once
#include <stdbool.h>

typedef enum {
    MODE_AMBILIGHT = 0,   /* mostrando frames de HyperHDR                   */
    MODE_STANDBY,         /* sin datos (timeout UDP o Wi-Fi caído)          */
    MODE_ALERT,           /* modo manual / alerta activado por el pulsador  */
} sys_mode_t;

void       sys_state_set_link(bool data_alive);   /* llegan datos o no      */
void       sys_state_set_wifi(bool connected);
bool       sys_state_toggle_alert(void);          /* devuelve nuevo valor   */
sys_mode_t sys_state_get_mode(void);              /* modo efectivo          */
const char *sys_mode_name(sys_mode_t m);
