/* SPDX-License-Identifier: GPL-3.0-or-later
 * Stereo BS.1770 K weighting, 400 ms sliding window in 100 ms hops.
 * Audio-thread private except for the published tenths of LUFS. */
#pragma once
#include <math.h>
#include <stdatomic.h>

typedef struct { double b0,b1,b2,a1,a2,z1[2],z2[2]; } LoudFilter;
static struct {
    LoudFilter shelf, hp;
    int hop, n, slot, count;
    double sum, energy[4];
} loud;
static atomic_int master_m = -990;
int master_lufs10(void) { return atomic_load_explicit(&master_m, memory_order_relaxed); }

static void loud_init(int rate) {
    const double pi = 3.141592653589793;
    double k = tan(pi*1681.974450955533/rate), q = .7071752369554196;
    const double vh = pow(10.,3.999843853973347/20.), vb = pow(vh,.4996667741545416);
    double d = 1+k/q+k*k;
    loud.shelf = (LoudFilter){(vh+vb*k/q+k*k)/d,2*(k*k-vh)/d,(vh-vb*k/q+k*k)/d,
                              2*(k*k-1)/d,(1-k/q+k*k)/d,{0},{0}};
    k = tan(pi*38.13547087602444/rate); q = .5003270373238773; d = 1+k/q+k*k;
    loud.hp = (LoudFilter){1,-2,1,2*(k*k-1)/d,(1-k/q+k*k)/d,{0},{0}};
    loud.hop = (rate+5)/10; loud.n = loud.slot = loud.count = 0; loud.sum = 0;
    atomic_store(&master_m,-990);
}
static inline double loud_filter(LoudFilter *f, int ch, double x) {
    double y = f->b0*x+f->z1[ch];
    f->z1[ch] = f->b1*x-f->a1*y+f->z2[ch];
    f->z2[ch] = f->b2*x-f->a2*y;
    return y;
}
static inline void loud_push(float l, float r) {
    double a = loud_filter(&loud.hp,0,loud_filter(&loud.shelf,0,l));
    double b = loud_filter(&loud.hp,1,loud_filter(&loud.shelf,1,r));
    loud.sum += a*a+b*b;
    if (++loud.n < loud.hop) return;
    loud.energy[loud.slot] = loud.sum; loud.slot = (loud.slot+1)&3;
    loud.sum = 0; loud.n = 0;
    if (loud.count < 4 && ++loud.count < 4) return;
    double e = (loud.energy[0]+loud.energy[1]+loud.energy[2]+loud.energy[3])/(4*loud.hop);
    int m = e > 1e-10 ? (int)lround(-6.91+100*log10(e)) : -990;
    atomic_store_explicit(&master_m,m < -990 ? -990 : m,memory_order_relaxed);
}
