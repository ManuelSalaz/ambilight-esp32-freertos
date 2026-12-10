#include "wifi_sta.h"
#include "rt_shared.h"
#include "sys_state.h"
#include <string.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "mdns.h"
#include <stdio.h>

static const char *TAG = "wifi";
static char s_ip[16] = "0.0.0.0";

const char *wifi_sta_ip(void) { return s_ip; }

/* Anuncia la ESP32 en la red local como <hostname>.local y publica el
 * servicio DDP, para no depender de la IP asignada por DHCP. */
static void mdns_start(void)
{
    ESP_ERROR_CHECK(mdns_init());
    ESP_ERROR_CHECK(mdns_hostname_set(CONFIG_RT_HOSTNAME));
    ESP_ERROR_CHECK(mdns_instance_name_set("RT Ambilight ESP32"));
    mdns_service_add(NULL, "_ddp", "_udp", CONFIG_RT_DDP_PORT, NULL, 0);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        /* Evento externo: se pierde la red -> modo espera inmediato */
        xEventGroupClearBits(net_events, NET_EVT_WIFI_CONNECTED);
        snprintf(s_ip, sizeof(s_ip), "0.0.0.0");
        sys_state_set_wifi(false);
        ESP_LOGW(TAG, "Wi-Fi desconectado, reintentando...");
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        ESP_LOGI(TAG, "Conectado. IP de la ESP32: %s  o  %s.local  (HyperHDR -> ddp, puerto %d)",
                 s_ip, CONFIG_RT_HOSTNAME, CONFIG_RT_DDP_PORT);
        sys_state_set_wifi(true);
        xEventGroupSetBits(net_events, NET_EVT_WIFI_CONNECTED);
    }
}

void wifi_sta_start(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    wifi_config_t wc = { 0 };
    strncpy((char *)wc.sta.ssid, CONFIG_RT_WIFI_SSID, sizeof(wc.sta.ssid) - 1);
    strncpy((char *)wc.sta.password, CONFIG_RT_WIFI_PASSWORD, sizeof(wc.sta.password) - 1);

    mdns_start();

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
    /* Sin ahorro de energía: reduce la latencia de recepción UDP */
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
}
