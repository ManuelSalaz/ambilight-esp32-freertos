#include "sys_state.h"
#include "freertos/FreeRTOS.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_data_alive = false;
static bool s_wifi_ok    = false;
static bool s_alert      = false;

void sys_state_set_link(bool alive)
{
    taskENTER_CRITICAL(&s_lock);
    s_data_alive = alive;
    taskEXIT_CRITICAL(&s_lock);
}

void sys_state_set_wifi(bool connected)
{
    taskENTER_CRITICAL(&s_lock);
    s_wifi_ok = connected;
    if (!connected) s_data_alive = false;
    taskEXIT_CRITICAL(&s_lock);
}

bool sys_state_toggle_alert(void)
{
    bool v;
    taskENTER_CRITICAL(&s_lock);
    s_alert = !s_alert;
    v = s_alert;
    taskEXIT_CRITICAL(&s_lock);
    return v;
}

/* Prioridad de modos: ALERTA > ESPERA > AMBILIGHT */
sys_mode_t sys_state_get_mode(void)
{
    sys_mode_t m;
    taskENTER_CRITICAL(&s_lock);
    if (s_alert)                          m = MODE_ALERT;
    else if (!s_wifi_ok || !s_data_alive) m = MODE_STANDBY;
    else                                  m = MODE_AMBILIGHT;
    taskEXIT_CRITICAL(&s_lock);
    return m;
}

const char *sys_mode_name(sys_mode_t m)
{
    switch (m) {
    case MODE_AMBILIGHT: return "AMBILIGHT";
    case MODE_STANDBY:   return "STANDBY";
    case MODE_ALERT:     return "ALERT";
    default:             return "?";
    }
}
