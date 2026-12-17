/* sample4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "sample4all.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void) {
    sa_init();
    SaVoice v;
    float m[8], x;
    int checked = 0;
    for (int p = 0; p < SA_PRESETS; p++) {
        int kit = sa_kit(p);
        for (int i = 0; i < 8; i++) m[i] = sa_presets[p].macro[i]/127.f;
        for (int k = 0; k < (kit ? SA_PADS : 1); k++) {
            SaSource src = sa_factory(p, k);
            assert(sa_pad(sa_notes[k]) == k);
            assert(sa_start(&v, src, 44100, kit, kit ? sa_notes[k] : 60, 105, m));
            float peak = 0;
            int n = 0;
            while (sa_next(&v, src, m, &x)) {
                assert(isfinite(x) && ++n < 100000);
                if (fabsf(x) > peak) peak = fabsf(x);
            }
            assert(n > 1000 && peak > .05f);
            checked++;
        }
    }
    SaSource hat = sa_factory(0,sa_pad(46));
    assert(sa_start(&v,hat,48000,1,46,127,m) && v.choke);
    sa_choke(&v,17);
    int n = 0;
    while (sa_next(&v,hat,m,&x)) n++;
    assert(n == 17+63);
    float buf[512] = {0};
    buf[511] = 1;
    SaSource stereo = {buf,256,2,48000};
    m[SA_REVERSE] = m[SA_TONE] = 1;
    assert(sa_start(&v,stereo,48000,0,72,127,m));
    assert(fabs(v.step + 2) < .001 && sa_next(&v,stereo,m,&x) && x > 0);
    m[SA_MODE] = 1;
    m[SA_START] = .25f;
    m[SA_LENGTH] = .5f;
    assert(sa_start(&v,stereo,48000,0,60,127,m));
    assert(v.first == 63 && v.end == 160);
    for (int i = 0; i < 5000; i++) assert(sa_next(&v,stereo,m,&x) && x == 0);
    assert(!sa_start(&v,(SaSource){0},44100,0,60,127,m));
    printf("sample4all OK: %d factory sounds, choke, tuning, reverse, trim and loop\n", checked);
    return 0;
}
