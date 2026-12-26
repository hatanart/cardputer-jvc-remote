// JVC infrared code: 38 kHz carrier, 8 address bits then 8 command bits,
// lowest bit first. The header is sent once; repeats come without it.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define JVC_CARRIER_HZ 38000
#define JVC_HDR_MARK 8400
#define JVC_HDR_SPACE 4200
#define JVC_MARK 525
#define JVC_ZERO 525
#define JVC_ONE 1725
#define JVC_PERIOD 60000        // start of one frame to the start of the next
#define JVC_FRAMES 3            // one key press: a frame and two repeats
#define JVC_MAX_SYMBOLS (1 + JVC_FRAMES * 18)

// One mark and one space in microseconds, laid out like the ESP32's RMT symbol:
// 15 bits time, 1 bit level, twice.
static inline uint32_t jvc_symbol(int level0, uint32_t us0, int level1, uint32_t us1)
{
    return us0 | (uint32_t)level0 << 15 | us1 << 16 | (uint32_t)level1 << 31;
}

static inline size_t jvc_build(uint8_t address, uint8_t command, uint32_t *out)
{
    const uint16_t bits = address | command << 8;
    size_t n = 0;
    for (int frame = 0; frame < JVC_FRAMES; frame++) {
        uint32_t used = 0;
        if (frame == 0) {
            out[n++] = jvc_symbol(1, JVC_HDR_MARK, 0, JVC_HDR_SPACE);
            used += JVC_HDR_MARK + JVC_HDR_SPACE;
        }
        for (int i = 0; i < 16; i++) {
            uint32_t space = bits >> i & 1 ? JVC_ONE : JVC_ZERO;
            out[n++] = jvc_symbol(1, JVC_MARK, 0, space);
            used += JVC_MARK + space;
        }
        // The closing mark, then silence. The silence can be longer than one
        // 15-bit time, so it is spread over three.
        uint32_t gap = (JVC_PERIOD - used - JVC_MARK) / 3;
        out[n++] = jvc_symbol(1, JVC_MARK, 0, gap);
        out[n++] = jvc_symbol(0, gap, 0, gap);
    }
    return n;
}
