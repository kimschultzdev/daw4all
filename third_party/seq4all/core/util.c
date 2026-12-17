/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * util: key tables, encoder helpers, a tiny formatter (no printf on the device), CRC-32. */
#include "s4a.h"
#include <stdarg.h>

const uint8_t WHITE_KEY[NWHITE] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
const uint8_t BLACK_KEY[NBLACK] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
const uint8_t TRICK_BTN[8] = {B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_ARP, B_SEQ};

int white_index(int key)
{
    for (int i = 0; i < NWHITE; i++)
        if (WHITE_KEY[i] == key) return i;
    return -1;
}
int black_index(int key)
{
    for (int i = 0; i < NBLACK; i++)
        if (BLACK_KEY[i] == key) return i;
    return -1;
}

void enc_add(int *v, int d, int lo, int hi) { *v = CLAMP(*v + d, lo, hi); }
void enc_wrap(int *v, int d, int n)
{
    if (n <= 0) return;
    *v = ((*v + d) % n + n) % n;
}
int enc_accel(int d)                 /* fast turns move further */
{
    int a = d < 0 ? -d : d;
    return a >= 4 ? d * 4 : a >= 2 ? d * 2 : d;
}

int s4_fmt(char *out, int max, const char *f, ...)
{
    va_list ap;
    va_start(ap, f);
    int n = 0;
    for (; *f && n < max - 1; f++) {
        if (*f != '%') { out[n++] = *f; continue; }
        f++;
        int zero = 0, plus = 0, width = 0;
        if (*f == '+') { plus = 1; f++; }
        if (*f == '0') { zero = 1; f++; }
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        char tmp[16];
        int t = 0;
        if (*f == 'd' || *f == 'u') {
            long v = *f == 'd' ? (long)va_arg(ap, int) : (long)va_arg(ap, unsigned);
            int neg = v < 0;
            unsigned long u = neg ? (unsigned long)(-v) : (unsigned long)v;
            do { tmp[t++] = (char)('0' + u % 10); u /= 10; } while (u && t < 15);
            if (neg) tmp[t++] = '-';
            else if (plus) tmp[t++] = '+';
            while (t < width && t < 15) tmp[t++] = zero ? '0' : ' ';
            if (zero && (neg || plus) && t > 1) {                 /* the sign goes first: -07 */
                for (int i = 0; i < t; i++)
                    if (tmp[i] == '-' || tmp[i] == '+') { char c = tmp[i]; tmp[i] = '0'; tmp[t - 1] = c; break; }
            }
            while (t && n < max - 1) out[n++] = tmp[--t];
        } else if (*f == 's') {
            const char *s = va_arg(ap, const char *);
            int l = (int)s4_strlen(s ? s : "");
            for (int i = l; i < width && n < max - 1; i++) out[n++] = ' ';
            for (int i = 0; i < l && n < max - 1; i++) out[n++] = s[i];
        } else if (*f == 'c') {
            out[n++] = (char)va_arg(ap, int);
        } else if (*f == '%') {
            out[n++] = '%';
        } else if (!*f) {
            break;
        }
    }
    out[n] = 0;
    va_end(ap);
    return n;
}

uint32_t s4_crc32(const void *p, int n)
{
    const uint8_t *b = p;
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *b++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}
