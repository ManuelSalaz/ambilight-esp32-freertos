#pragma once
/* Conecta la ESP32 en modo estación. Los eventos de conexión/desconexión
 * actualizan el estado del sistema (pérdida de Wi-Fi => modo espera). */
void wifi_sta_start(void);

/* IP actual como texto ("0.0.0.0" si no hay conexión) */
const char *wifi_sta_ip(void);
