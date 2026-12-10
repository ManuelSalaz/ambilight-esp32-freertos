/*
 * ddp.h - Parser del protocolo DDP (Distributed Display Protocol).
 *
 * Es el protocolo que usa el driver "ddp" de HyperHDR
 * (sources/led-drivers/net/DriverNetDDP.cpp), puerto UDP 4048.
 *
 * Cabecera (10 bytes, o 14 si el flag TIMECODE está activo):
 *   byte 0   : flags  -> VER(bits 7-6 = 01) | TIMECODE(0x10) | PUSH(0x01)
 *   byte 1   : secuencia (4 bits bajos, 1..15; 0 = no usada)
 *   byte 2   : tipo de dato (0x0B = RGB 8 bits)
 *   byte 3   : destino (0x01 = display por defecto)
 *   byte 4-7 : offset de datos en bytes (big-endian)
 *   byte 8-9 : longitud de datos en bytes (big-endian)
 *
 * HyperHDR divide frames > 480 LEDs en varios paquetes con el mismo número de
 * secuencia; sólo el último lleva PUSH. La secuencia avanza una vez por frame.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define DDP_HEADER_LEN      10
#define DDP_HEADER_LEN_TC   14
#define DDP_FLAG_VER_MASK   0xC0
#define DDP_FLAG_VER1       0x40
#define DDP_FLAG_TIMECODE   0x10
#define DDP_FLAG_STORAGE    0x08
#define DDP_FLAG_REPLY      0x04
#define DDP_FLAG_QUERY      0x02
#define DDP_FLAG_PUSH       0x01
#define DDP_SEQ_MASK        0x0F
#define DDP_DEFAULT_PORT    4048

typedef struct {
    bool           push;      /* último paquete del frame -> mostrar       */
    uint8_t        seq;       /* 0 = sin secuencia, 1..15                  */
    uint8_t        type;
    uint32_t       offset;    /* offset en bytes dentro del frame          */
    uint16_t       len;       /* bytes de color en este paquete            */
    const uint8_t *data;      /* puntero a los datos dentro del buffer     */
} ddp_packet_t;

/* Valida y decodifica un datagrama. Devuelve false si no es DDP válido. */
bool ddp_parse(const uint8_t *buf, size_t n, ddp_packet_t *out);

/*
 * Copia los datos del paquete al buffer RGB del frame respetando el offset
 * (recorta lo que no quepa). Devuelve el nº de bytes copiados.
 */
size_t ddp_copy_into(const ddp_packet_t *p, uint8_t *rgb, size_t rgb_cap);

/*
 * Nº de frames perdidos entre dos secuencias consecutivas de frame.
 * La secuencia de DDP es cíclica 1..15 (el 0 se ignora).
 */
uint32_t ddp_seq_gap(uint8_t prev, uint8_t cur);
