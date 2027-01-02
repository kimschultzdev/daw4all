/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of edit.c (included there, in order: not compiled on its own). */
/* ---- MIX ------------------------------------------------------------------------------
 * Strips: the channels, "+" (add a channel), then FX A, FX B and MASTER, which stay on screen at the
 * right. A strip has the same width whatever the number of channels; g_ui.mix_bank is the first
 * channel shown and follows the selection. The special strips have negative numbers, so they never
 * collide with a channel.
 *
 * Row numbers are not screen order (mix_rows is), so newer rows could join without moving old ones.
 * Channel: 0 COMP, 1 SEND A, 2 SEND B, 3 EQ LO, 4 EQ HI, 5 PAN, 6 VOL, 7 arm, 8 mute, 9 solo, 10 auto,
 *          11 EQ MID, 12 DUCK
 * Return:  0, 1, 3 the effect's settings, 2 RETURN, 4 the effect
 * Master:  0 COMP, 6 VOL */
#define MIX_ROWS 13
static const int MIX_ROW_PARAM[MIX_ROWS] = { P_COMP, P_SENDA, P_SENDB, P_EQLO, P_EQHI, P_PAN, P_VOL, -1, -2, -3, -4, P_EQMID, P_DUCK };
int mix_rows(int ch, int out[MIX_ROWS]) {
    static const int CH[MIX_ROWS] = { 0, 12, 1, 2, 3, 11, 4, 5, 6, 7, 8, 9, 10 }, FX[5] = { MIX_FX_TYPE, 0, 1, 3, 2 }, MA[2] = { 0, 6 };
    const int *r = ch >= 0 ? CH : ch == MIX_MASTER ? MA : FX, n = ch >= 0 ? MIX_ROWS : ch == MIX_MASTER ? 2 : ch == MIX_ADD ? 0 : 5;
    memcpy(out, r, sizeof(int) * (size_t)n);
    return n;
}
/* the setting behind a row; NULL = the row is a button, or not on this strip */
uint8_t *mix_ref(int ch, int row) {
    Song *s = &g_song;
    if (row < 0 || row >= MIX_ROWS) return NULL;
    if (ch >= 0) return ch < s->track_count && MIX_ROW_PARAM[row] >= 0 ? &s->tr[ch].p[MIX_ROW_PARAM[row]] : NULL;
    if (ch == MIX_FX_A) return row == 0 ? &s->dly_time : row == 1 ? &s->dly_fb : row == 2 ? &s->ret_a : row == 3 ? &s->fx_p3[0] : NULL;
    if (ch == MIX_FX_B) return row == 0 ? &s->rev_size : row == 1 ? &s->rev_damp : row == 2 ? &s->ret_b : row == 3 ? &s->fx_p3[1] : NULL;
    if (ch == MIX_MASTER) return row == 0 ? &s->comp : row == 6 ? &s->master_vol : NULL;
    return NULL;
}
static int mix_row_of(int k) { for (int i = 0; i < MIX_ROWS; i++) if (MIX_ROW_PARAM[i] == k) return i; return 0; }
static int mix_default(int ch, int row) {
    static const uint8_t CH[MIX_ROWS] = { [1] = 0, [2] = 18, [3] = 64, [4] = 64, [5] = 64, [6] = 80, [11] = 64 };
    if (ch >= 0) return CH[row];
    if (ch == MIX_MASTER) return row == 6 ? 100 : 30;
    return row == 2 ? 100 : fx_default(g_song.fx_type[ch == MIX_FX_B])[row == 3 ? 2 : row];
}
/* put an effect on a return, with its own starting settings */
void mix_set_fx(int ch, int type) {
    int k = ch == MIX_FX_B;
    type = (type % NFX + NFX) % NFX;
    const uint8_t *d = fx_default(type);
    undo_push(540 + k); song_lock();
    g_song.fx_type[k] = (uint8_t)type;
    *mix_ref(ch, 0) = d[0]; *mix_ref(ch, 1) = d[1]; *mix_ref(ch, 3) = d[2];
    song_unlock();
    ui_toast("FX %c: %s  \xC2\xB7  %s", k ? 'B' : 'A', FX_NAME[type], FX_ABOUT[type]);
}
void mix_turn(int ch, int row, int d) {
    if ((ch == MIX_FX_A || ch == MIX_FX_B) && row == MIX_FX_TYPE) { mix_set_fx(ch, g_song.fx_type[ch == MIX_FX_B] + (d > 0 ? 1 : -1)); return; }
    uint8_t *v = mix_ref(ch, row);
    if (!v) return;
    undo_push(850 + (ch + 4) * 100 + row); song_lock(); *v = (uint8_t)clampi(*v + d, 0, 127); song_unlock();
    g_ui.dirty = 1;
}
void mix_reset(int ch, int row) {
    uint8_t *v = mix_ref(ch, row);
    if (!v) return;
    undo_push(0); song_lock(); *v = (uint8_t)mix_default(ch, row); song_unlock();
    g_ui.dirty = 1;
}
/* the channel part of the mixer: how many there are to scroll through, "+" included */
int mix_count(void) { return g_song.track_count + (g_song.track_count < MAX_TRACKS); }
void mix_select(int ch) {
    int row = g_ui.mix_row, rows[MIX_ROWS], n = mix_rows(ch, rows), ok = 0;
    g_ui.mix_ch = ch;
    for (int i = 0; i < n; i++) ok |= rows[i] == row;
    if (!ok) g_ui.mix_row = ch == MIX_MASTER ? (row == 0 ? 0 : 6) : n ? rows[0] : 0;
    int at = ch >= 0 ? ch : ch == MIX_ADD ? g_song.track_count : -1, fit = mix_fit(), top = mix_count() - fit;
    if (at >= 0 && at < g_ui.mix_bank) g_ui.mix_bank = at;
    if (at >= g_ui.mix_bank + fit) g_ui.mix_bank = at - fit + 1;
    g_ui.mix_bank = clampi(g_ui.mix_bank, 0, top > 0 ? top : 0);
    if (ch >= 0) g_ui.track = ch;
    g_ui.dirty = 1;
}
/* A + sticks on DUCK edits the shared key. Leave a tap and A + arrows alone. */
int mix_duck_button(void) {
    if (g_ui.tab == TAB_MIX && !g_ui.overlay && g_ui.mix_ch >= 0 && g_ui.mix_row == 12 && pad_layer() == LAYER_PLAIN)
        for (int b = 0; b < B_COUNT; b++)
            if (g_pad.down[b] && g_pad.action[b] == ACT_OK && g_pad.layer_at_press[b] == LAYER_PLAIN) return b;
    return -1;
}
static void mix_duck_turn(int i, int step) {
    Duck *d = &g_song.duck;
    uint16_t *v[] = { &d->pad, &d->attack, &d->hold, &d->release };
    const int max[] = { SA_PADS, DUCK_ATTACK_MAX, DUCK_HOLD_MAX, DUCK_RELEASE_MAX };
    int next = clampi(*v[i] + step, i == 3, max[i]);
    if (!i && !smp_slices(&g_song.tr[duck_source(&g_song)])) { /* channel, kick, then remaining pads in bank order */
        int kick = sa_pad(36) + 1;
        int at = d->pad == kick ? 1 : d->pad && d->pad < kick ? d->pad + 1 : d->pad;
        at = clampi(at + step, 0, SA_PADS);
        next = at == 1 ? kick : at && at <= kick ? at - 1 : at;
    }
    if (next == *v[i]) return;
    static const char *const label[] = { "Duck key", "Duck attack", "Duck hold", "Duck release" };
    undo_named(30000 + i, label[i]); song_lock(); *v[i] = (uint16_t)next; song_unlock();
    g_ui.dirty = 1;
}
#include "mix_insert.c"
static void mix_action(int a) {
    if (g_ui.mix_ch >= g_song.track_count || (g_ui.mix_ch == MIX_ADD && g_song.track_count >= MAX_TRACKS)) g_ui.mix_ch = g_song.track_count - 1;
    int ch = g_ui.mix_ch, row = g_ui.mix_row, held = ok_held(), rows[MIX_ROWS], n = mix_rows(ch, rows), at = 0;
    for (int i = 0; i < n; i++) if (rows[i] == row) at = i;
    if (held) { mix_turn(ch, row, a == ACT_RIGHT ? 1 : a == ACT_LEFT ? -1 : a == ACT_UP ? 4 : a == ACT_DOWN ? -4 : 0); return; }
    switch (a) {
    case ACT_LEFT: case ACT_RIGHT: {                 /* channels, +, FX A, FX B, MASTER, and round again */
        int cn = mix_count(), all = cn + 3, i = ch >= 0 ? ch : ch == MIX_ADD ? cn - 1 : cn + (ch == MIX_FX_A ? 0 : ch == MIX_FX_B ? 1 : 2);
        i = (i + (a == ACT_RIGHT ? 1 : -1) + all) % all;
        mix_select(i < g_song.track_count ? i : i < cn ? MIX_ADD : i == cn ? MIX_FX_A : i == cn + 1 ? MIX_FX_B : MIX_MASTER);
        break; }
    case ACT_ZOOM_OUT: case ACT_ZOOM_IN:             /* L2 / R2: a screen of channels */
        mix_select(clampi((ch >= 0 ? ch : g_ui.mix_bank) + (a == ACT_ZOOM_IN ? mix_fit() : -mix_fit()), 0, g_song.track_count - 1));
        break;
    case ACT_UP: case ACT_DOWN: if (n) g_ui.mix_row = rows[clampi(at + (a == ACT_UP ? -1 : 1), 0, n - 1)]; break;
    case ACT_OK:
        if (ch == MIX_ADD) {
            undo_push(0); int nt = song_add_track();
            if (nt >= 0) { track_clamp_ui(); g_ui.mix_row = 6; mix_select(nt); ui_toast("%s added", g_song.tr[nt].name); }
        } else if (ch < 0) {
            if (row == MIX_FX_TYPE && ch != MIX_MASTER) mix_set_fx(ch, g_song.fx_type[ch == MIX_FX_B] + 1);
            else ui_toast("Hold A + d-pad changes it  \xC2\xB7  B resets");
        }
        else if (row == 3 || row == 4 || row == 11) {
            g_ui.overlay = OV_INSERT; ins_preset = ins_find(&g_song.tr[ch]); ins_listen = -1;
            g_ui.ov_sel = 1 + INS_GAIN + (row == 3 ? 0 : row == 11 ? 3 : 6);
        }
        else if (row == 0) ui_toast("Hold A + d-pad to change COMP   /   A on EQ opens inserts");
        else if (row == 7) arm_toggle(ch);           /* A on R arms (FN + A arms anywhere) */
        else if (row == 12) {                        /* A on DUCK: this channel becomes the source */
            undo_push(0); song_lock(); g_song.duck_src = (uint8_t)(ch + 1); song_unlock();
            ui_toast("DUCK now follows %s  \xC2\xB7  hold A + d-pad on other channels sets how deep", g_song.tr[ch].name);
        }
        else if (row == 8) { undo_push(0); song_lock(); g_song.tr[ch].mute ^= 1; song_unlock(); }
        else if (row == 9) { undo_push(0); song_lock(); g_song.tr[ch].solo ^= 1; song_unlock(); }
        else if (row == 10) automation_add(ch);
        else ui_toast("Hold A + d-pad changes it  \xC2\xB7  B resets  \xC2\xB7  " FN_KEY " + A arms the channel");
        break;
    case ACT_BACK:
        if ((ch == MIX_FX_A || ch == MIX_FX_B) && row == MIX_FX_TYPE) mix_set_fx(ch, ch == MIX_FX_A ? FX_DELAY : FX_REVERB);
        else mix_reset(ch, row);
        break;
    case ACT_ALT: if (ch >= 0) automation_add(ch); else if (ch == MIX_FX_A || ch == MIX_FX_B) mix_set_fx(ch, g_song.fx_type[ch == MIX_FX_B] + 1); break;
    case ACT_MENU: if (ch >= 0) { g_ui.track = ch; audition_sound(ch, 100); } break;
    }
}
