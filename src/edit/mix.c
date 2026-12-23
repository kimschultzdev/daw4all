/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- MIX ------------------------------------------------------------------------------ */
/* MIX rows, top to bottom: 0 COMP, 1 SEND A, 2 SEND B, 3 EQ LO, 4 EQ HI, 5 PAN, 6 VOL, 7 MUTE, 8 SOLO.
 * SEND A and SEND B are the two effect returns: A = delay, B = reverb. They are
 * real strips with their own return level, and only the returns feed the master.
 * MASTER uses row 0 (COMP) and row 6 (VOL).
 * Channels are variable: the mixer shows a bank of up to MIX_VIS channels plus
 * FX A, FX B and MASTER. MIX_FX_A/B/MASTER are negative, so they never collide
 * with a channel number when the channel count changes. */
#define MIX_VIS 8
#define MIX_ROWS 13
/* 1.25: rows 11 EQ MID and 12 DUCK are new; they sit on screen at MIX_ORDER's places
 * (DUCK under COMP, EQ MID between EQ LO and EQ HI), so the older row numbers stay. */
static const int MIX_ROW_PARAM[MIX_ROWS] = { P_COMP, P_SENDA, P_SENDB, P_EQLO, P_EQHI, P_PAN, P_VOL, -1, -2, -3, -4, P_EQMID, P_DUCK };
static const int MIX_ORDER[MIX_ROWS] = { 0, 12, 1, 2, 3, 11, 4, 5, 6, 7, 8, 9, 10 };
static int mix_row_step(int row, int d) {
    int k = 0;
    for (int i = 0; i < MIX_ROWS; i++) if (MIX_ORDER[i] == row) k = i;
    return MIX_ORDER[clampi(k + d, 0, MIX_ROWS - 1)];
}
static int mix_nvis(void) {
    int n = g_song.track_count - g_ui.mix_bank;
    if (n > MIX_VIS) n = MIX_VIS;
    if (n < 1) n = 1;
    return n;
}
static int mix_strip_ch(int strip) {
    int nv = mix_nvis();
    if (strip < nv) return g_ui.mix_bank + strip;
    if (strip == nv) return MIX_FX_A;
    if (strip == nv + 1) return MIX_FX_B;
    return MIX_MASTER;
}
static int mix_ch_strip(int ch) {
    if (ch >= 0) return ch - g_ui.mix_bank;
    if (ch == MIX_FX_A) return mix_nvis();
    if (ch == MIX_FX_B) return mix_nvis() + 1;
    return mix_nvis() + 2;
}
static uint8_t *mix_global(int ch, int row) {
    Song *s = &g_song;
    if (ch == MIX_FX_A) { uint8_t *F[MIX_ROWS] = { [0] = &s->dly_time, [1] = &s->dly_fb, [2] = &s->ret_a }; return F[row]; }
    if (ch == MIX_FX_B) { uint8_t *F[MIX_ROWS] = { [0] = &s->rev_size, [1] = &s->rev_damp, [2] = &s->ret_b }; return F[row]; }
    if (ch == MIX_MASTER) { uint8_t *M[MIX_ROWS] = { [0] = &s->comp, [6] = &s->master_vol }; return M[row]; }
    return NULL;
}
static void mix_action(int a) {
    int ch = g_ui.mix_ch, row = g_ui.mix_row, held = ok_held();
    if (g_ui.mix_bank < 0) g_ui.mix_bank = 0;
    if (g_ui.mix_bank > g_song.track_count - 1) g_ui.mix_bank = (g_song.track_count - 1) / MIX_VIS * MIX_VIS;
    if (ch >= g_song.track_count) ch = g_ui.mix_ch = g_song.track_count - 1;
    if (!held) {
        switch (a) {
        case ACT_LEFT: case ACT_RIGHT: {
            int nv = mix_nvis(), seq = nv + 3;
            if (ch >= 0 && (ch < g_ui.mix_bank || ch >= g_ui.mix_bank + nv)) ch = g_ui.mix_bank;
            int strip = mix_ch_strip(ch);
            strip = (strip + (a == ACT_RIGHT ? 1 : -1) + seq) % seq;
            ch = mix_strip_ch(strip);
            g_ui.mix_ch = ch;
            if (ch < 0 && (row >= 11 || !mix_global(ch, row))) g_ui.mix_row = ch == MIX_MASTER && row >= 3 ? 6 : 0;
            if (ch >= 0) g_ui.track = ch;
            break;
        }
        case ACT_ZOOM_OUT: case ACT_ZOOM_IN: {           /* L2 / R2: mixer bank */
            int maxb = (g_song.track_count - 1) / MIX_VIS * MIX_VIS;
            g_ui.mix_bank = clampi(g_ui.mix_bank + (a == ACT_ZOOM_IN ? MIX_VIS : -MIX_VIS), 0, maxb);
            g_ui.mix_ch = g_ui.mix_bank;
            g_ui.track = g_ui.mix_ch;
            ui_toast("Mixer channels %d-%d", g_ui.mix_bank + 1, g_ui.mix_bank + mix_nvis());
            break;
        }
        case ACT_UP: case ACT_DOWN:
            if (ch == MIX_MASTER) g_ui.mix_row = a == ACT_DOWN ? 6 : 0;
            else if (ch < 0) g_ui.mix_row = clampi(row + (a == ACT_UP ? -1 : 1), 0, 2);
            else g_ui.mix_row = mix_row_step(row, a == ACT_UP ? -1 : 1);
            break;
        case ACT_OK:
            if (ch >= 0 && ch < g_song.track_count) {
                if (row == 7) arm_toggle(ch);             /* A on R arms (FN + A arms anywhere) */
                else if (row == 12) {                     /* A on DUCK: this channel becomes the source */
                    undo_push(0); song_lock(); g_song.duck_src = (uint8_t)(ch + 1); song_unlock();
                    ui_toast("DUCK now follows %s  \xC2\xB7  hold A + d-pad on other channels sets how deep", g_song.tr[ch].name);
                }
                else if (row >= 11) ui_toast("Hold A + d-pad changes it  \xC2\xB7  B resets%s", row == 12 ? "  \xC2\xB7  A: this channel is the source" : "");
                else if (row < 7) ui_toast("Hold A + d-pad changes it  \xC2\xB7  B resets  \xC2\xB7  " FN_KEY " + A arms the channel");
                else if (row == 8) { undo_push(0); song_lock(); g_song.tr[ch].mute ^= 1; song_unlock(); }
                else if (row == 9) { undo_push(0); song_lock(); g_song.tr[ch].solo ^= 1; song_unlock(); }
                else if (row == 10) automation_add(ch);
            }
            break;
        case ACT_BACK:
            if (ch >= 0 && ch < g_song.track_count && MIX_ROW_PARAM[row] >= 0) {
                static const int DEF[NPARAMS] = { [P_VOL] = 80, [P_PAN] = 64, [P_SENDA] = 0, [P_SENDB] = 18, [P_EQLO] = 64, [P_EQHI] = 64, [P_EQMID] = 64, [P_DUCK] = 0 };
                undo_push(0); set_param(ch, MIX_ROW_PARAM[row], DEF[MIX_ROW_PARAM[row]]);
            }
            break;
        case ACT_ALT:                                    /* add an automation mapping on the selected channel */
            if (ch >= 0 && ch < g_song.track_count) automation_add(ch);
            break;
        case ACT_MENU: if (ch >= 0 && ch < g_song.track_count) { g_ui.track = ch; audition(ch, track_note(ch), 100); } break;
        }
        if (g_ui.mix_ch >= 0 && g_ui.mix_ch < g_song.track_count) g_ui.track = g_ui.mix_ch;
        return;
    }
    int d = a == ACT_RIGHT ? 1 : a == ACT_LEFT ? -1 : a == ACT_UP ? 4 : a == ACT_DOWN ? -4 : 0;
    if (!d) return;
    if (ch >= 0 && ch < g_song.track_count && MIX_ROW_PARAM[row] >= 0) { undo_push(500 + row); set_param(ch, MIX_ROW_PARAM[row], g_song.tr[ch].p[MIX_ROW_PARAM[row]] + d); }
    else if (ch < 0) {
        uint8_t *v = mix_global(ch, row);
        if (v) { undo_push(520 + row + ch * 8); song_lock(); *v = (uint8_t)clampi(*v + d, 0, 127); song_unlock(); }
    }
}
