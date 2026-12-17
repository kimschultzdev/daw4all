/* SPDX-License-Identifier: GPL-3.0-or-later
 * seq4all: a MIDI sequencer firmware for the M-VAVE FM-1.
 * Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 *
 * s4a_platform.h: the whole boundary between the core and a platform (app on the FM-1, platform/sim on a
 * computer). Only s4a_ and pf_ names and S4A_ macros, so it sits beside fm1-base's plat.h without a clash. */
#pragma once
#include <stdint.h>

#define S4A_NBTN 14                  /* FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+ (fm1-base's order) */
#define S4A_NENC 7                   /* SELECT ALGO PRESET K1 K2 K3 K4 */
#define S4A_NKEYS 27                 /* F3 .. G5 */
#define S4A_BAND_H 24                /* the screen is drawn in bands of 240 x 24 */

typedef struct {
    uint32_t btn, keys;              /* held */
    int16_t enc[S4A_NENC];           /* detents since the last call */
    uint16_t master;                 /* 0..4095 */
    uint8_t vel[S4A_NKEYS];          /* velocity of the last press of each key, 1..127 */
} S4AInput;

/* MIDI out ports (bits) */
#define S4A_PORT_USB 1u
#define S4A_PORT_BLE 2u              /* the computer or phone connected to the FM-1 */
#define S4A_PORT_BLEDEV 4u           /* the Bluetooth MIDI device the FM-1 connected to */
#define S4A_OBJ_COUNT 27             /* store objects: settings, panel, BLE, 8 projects x 3 */

/* the platform calls these */
void s4a_init(void);
void s4a_loop(const S4AInput *in);   /* input, the scheduler, and a redraw when one is due */
void s4a_input(const S4AInput *in);  /* the same without drawing (between frames) */
void s4a_tick(void);                 /* 1 kHz, from the timer interrupt */
void s4a_midi_in(uint8_t st, uint8_t d1, uint8_t d2, int port);   /* port 0 USB, 1 Bluetooth, 2 TRS; F8 may come from
                                                                    * the tick, everything else from the main loop */
void s4a_panic(void);                /* every note off now */
void s4a_say(const char *a, const char *b);   /* a short message on screen */
extern uint16_t s4a_band[240 * S4A_BAND_H];   /* the band buffer (native RGB565) */

/* the core calls these */
uint32_t pf_ms(void);
void pf_midi(uint32_t ports, uint8_t st, uint8_t d1, uint8_t d2);   /* main loop or tick */
void pf_blit(int y, int h, const uint16_t *px);                     /* one band, 240 x h, native RGB565 */
void pf_leds(uint32_t buttons, uint32_t keys);
int pf_store_save(int obj, const void *p, int n);                   /* 0 ok */
int pf_store_load(int obj, void *p, int max);                       /* bytes (at most max), < 0 none */
uint32_t pf_lock(void);
void pf_unlock(uint32_t f);
void pf_backlight(int level);                                       /* 1..4 */
int pf_ble_on(void);
void pf_ble_enable(int on);
int pf_ble_connected(void);                                         /* a computer */
int pf_bledev_state(void);                                          /* 0 none, 1 scanning, 2 connecting, 3 ready */
void pf_bledev_scan(int on);
int pf_bledev_found(int i, char name[24]);                          /* 1 = there is device i */
void pf_bledev_connect(int i);
void pf_bledev_disconnect(void);
int pf_usb_host_state(void);                                        /* 0 off, 1 looking, 2 connected */
void pf_usb_host(int on);
const char *pf_usb_host_name(void);
int pf_battery(void);                                               /* 0..3, 4 = USB power, -1 unknown */
