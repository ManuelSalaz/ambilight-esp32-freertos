#include "led_output.h"
#include "led_strip.h"
#include "esp_log.h"

static const char *TAG = "led_out";
static led_strip_handle_t s_strip;
static volatile bool      s_ready = false;
/* LEDs activos = los que envía HyperHDR (auto-detección). Arranca en el
 * máximo para que en ESPERA "respire" toda la tira, sea del largo que sea. */
static uint16_t           s_active = NUM_LEDS;
static frame_t            s_shown;   /* último frame mostrado (protegido por strip_mutex) */

#define SCALE(v) ((uint8_t)(((uint32_t)(v) * CONFIG_RT_MAX_BRIGHTNESS) / 100U))

static void strip_create(uint16_t n)
{
    led_strip_config_t strip_cfg = {
        .strip_gpio_num = CONFIG_RT_LED_GPIO,
        .max_leds       = n,
        .led_model      = LED_MODEL_WS2812,
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
        .flags = { .invert_out = false },
    };
    led_strip_rmt_config_t rmt_cfg = {
        .clk_src           = RMT_CLK_SRC_DEFAULT,
        .resolution_hz     = 10 * 1000 * 1000,   /* 10 MHz -> 0.1 µs por tick */
        .mem_block_symbols = 0,                  /* valor por defecto         */
        .flags = { .with_dma = false },
    };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &s_strip));
    s_active = n;
}

void led_output_init(void)
{
    strip_create(NUM_LEDS);
    ESP_ERROR_CHECK(led_strip_clear(s_strip));
    s_ready = true;
    ESP_LOGI(TAG, "WS2812 lista: hasta %d LEDs en GPIO %d (core %d); el numero real lo fija HyperHDR",
             NUM_LEDS, CONFIG_RT_LED_GPIO, xPortGetCoreID());
}

/*
 * Auto-detección del largo: si HyperHDR cambia el nº de LEDs, se recrea el
 * driver RMT con ese largo. Así la trama dura sólo n x 30 µs (no el máximo)
 * y el tiempo de ejecución C de la tarea de refresco no crece innecesariamente.
 * Ocurre sólo cuando cambia la configuración (evento raro), bajo strip_mutex.
 */
static void strip_resize(uint16_t n)
{
    if (n == 0 || n > NUM_LEDS || n == s_active) return;
    led_strip_clear(s_strip);          /* apaga los LEDs que sobran */
    led_strip_del(s_strip);
    strip_create(n);
    ESP_LOGI(TAG, "HyperHDR envia %u LEDs -> tira ajustada a %u LEDs", n, n);
}

bool led_output_ready(void) { return s_ready; }

static void draw_ambilight(const frame_t *f)
{
    uint16_t n = f->num_leds;
    for (uint16_t i = 0; i < s_active; i++) {
        if (i < n) {
            const uint8_t *c = &f->rgb[i * 3];
            led_strip_set_pixel(s_strip, i, SCALE(c[0]), SCALE(c[1]), SCALE(c[2]));
        } else {
            led_strip_set_pixel(s_strip, i, 0, 0, 0);
        }
    }
}

/* "Respiración" azul tenue, periodo 4 s */
static void draw_standby(int64_t now_us)
{
    uint32_t ph  = (uint32_t)((now_us / 1000) % 4000);       /* 0..3999 ms */
    uint32_t tri = ph < 2000 ? ph : 4000 - ph;               /* 0..2000    */
    uint8_t  b   = (uint8_t)(2 + (tri * 30) / 2000);         /* 2..32      */
    for (uint16_t i = 0; i < s_active; i++) {
        led_strip_set_pixel(s_strip, i, 0, 0, b);
    }
}

/* Color de alerta fijo (rojo) */
static void draw_alert(void)
{
    for (uint16_t i = 0; i < s_active; i++) {
        led_strip_set_pixel(s_strip, i, SCALE(255), 0, 0);
    }
}

bool led_output_show(sys_mode_t mode, const frame_t *frame, int64_t now_us, TickType_t wait)
{
    if (!s_ready) return false;

    /* ---- Sección crítica sobre el recurso compartido "tira WS2812" ---- */
    if (xSemaphoreTake(strip_mutex, wait) != pdTRUE) {
        return false;
    }
    /* frame == NULL -> no llegó uno nuevo: se repite el último guardado */
    if (frame) {
        s_shown = *frame;
        strip_resize(frame->num_leds);
    }
    switch (mode) {
    case MODE_AMBILIGHT: draw_ambilight(&s_shown); break;
    case MODE_STANDBY:   draw_standby(now_us);  break;
    case MODE_ALERT:     draw_alert();          break;
    }
    /* Transmite por RMT y espera fin de trama (~30 µs/LED) */
    esp_err_t err = led_strip_refresh(s_strip);
    xSemaphoreGive(strip_mutex);
    /* ------------------------------------------------------------------- */

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "led_strip_refresh: %s", esp_err_to_name(err));
    }
    return true;
}
