// Decodes what jvc_build() makes, for all 65536 codes.
// cc -Wall -o /tmp/test_jvc test/test_jvc.c && /tmp/test_jvc
#include <stdio.h>
#include "../main/jvc.h"

int main(void)
{
    for (int v = 0; v < 65536; v++) {
        uint8_t a = v >> 8, c = v;
        uint32_t s[JVC_MAX_SYMBOLS];
        size_t n = jvc_build(a, c, s), at = 0;
        #define BAD(why) return printf("%02X-%02X: %s\n", a, c, why), 1
        if (n != JVC_MAX_SYMBOLS) BAD("length");
        for (size_t i = 0; i < n; i++)
            if (!(s[i] & 32767) || !(s[i] >> 16 & 32767) || s[i] >> 31) BAD("zero time or level");
        if (s[at++] != (8400u | 1u << 15 | 4200u << 16)) BAD("header");
        for (int f = 0; f < JVC_FRAMES; f++) {
            uint32_t total = f ? 0 : 12600;
            int got[2] = {0, 0};
            for (int i = 0; i < 16; i++, at++) {
                uint32_t mark = s[at] & 32767, space = s[at] >> 16 & 32767;
                if (!(s[at] >> 15 & 1) || mark != 525) BAD("mark");
                got[i / 8] |= (space > 1000) << i % 8;      // lowest bit first
                total += mark + space;
            }
            if (got[0] != a || got[1] != c) BAD("bits");
            if (!(s[at] >> 15 & 1) || (s[at + 1] >> 15 & 1)) BAD("end mark");
            uint32_t gap = (s[at] >> 16 & 32767) + (s[at + 1] & 32767) + (s[at + 1] >> 16 & 32767);
            total += 525 + gap;
            if (gap < 8000 || total < 59990 || total > 60000) BAD("frame period");
            at += 2;
        }
    }
    puts("65536 codes ok");
    return 0;
}
