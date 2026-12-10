#include "ddp.h"
#include <string.h>

bool ddp_parse(const uint8_t *buf, size_t n, ddp_packet_t *out)
{
    if (n < DDP_HEADER_LEN) return false;

    uint8_t flags = buf[0];
    if ((flags & DDP_FLAG_VER_MASK) != DDP_FLAG_VER1) return false;
    if (flags & (DDP_FLAG_QUERY | DDP_FLAG_REPLY))   return false; /* no son datos */

    size_t hdr = (flags & DDP_FLAG_TIMECODE) ? DDP_HEADER_LEN_TC : DDP_HEADER_LEN;
    if (n < hdr) return false;

    out->push   = (flags & DDP_FLAG_PUSH) != 0;
    out->seq    = buf[1] & DDP_SEQ_MASK;
    out->type   = buf[2];
    out->offset = ((uint32_t)buf[4] << 24) | ((uint32_t)buf[5] << 16) |
                  ((uint32_t)buf[6] << 8)  |  (uint32_t)buf[7];
    out->len    = (uint16_t)(((uint16_t)buf[8] << 8) | buf[9]);
    out->data   = buf + hdr;

    /* La longitud declarada no puede exceder lo recibido */
    if ((size_t)out->len > n - hdr) return false;
    return true;
}

size_t ddp_copy_into(const ddp_packet_t *p, uint8_t *rgb, size_t rgb_cap)
{
    if (p->offset >= rgb_cap) return 0;
    size_t room = rgb_cap - p->offset;
    size_t cnt  = p->len < room ? p->len : room;
    memcpy(rgb + p->offset, p->data, cnt);
    return cnt;
}

uint32_t ddp_seq_gap(uint8_t prev, uint8_t cur)
{
    if (prev == 0 || cur == 0 || prev == cur) return 0;
    /* ciclo de 15 valores: 1..15 */
    int d = ((int)cur - (int)prev + 15) % 15;   /* 1 => consecutivo */
    return d > 0 ? (uint32_t)(d - 1) : 0;
}
