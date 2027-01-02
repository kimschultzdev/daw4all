/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Native MIX overlay. Control IDs are local to OV_INSERT. */
#include "../insert_eq.h"
static void ins_hit(int id, int x, int y, int w, int h) {
    ui_input_add(&g_ui_input, (UiControl){ .rect = {x,y,w,h}, .id = UI_CTL_OVERLAY_ROW_BASE + id });
}
static void ins_button(int id, int x, int y, int w, int h, const char *name, Col color) {
    rbox(x,y,w,h,3,PANEL2);
    text_c(F_SEMI,S_SM,x+w/2,vcen(S_SM,y,h),color,name);
    ins_hit(id,x,y,w,h);
}
/* Exact magnitude of the cascaded bells using the DSP's warped frequencies. */
static void ins_plot(int x, int y, int w, int h, const float *v, int selected) {
    int half = h/2, prev = 0;
    InsBell eq[3];
    fill(x,y,w,h,BG);
    for (int i = 1; i < 10; i++) vline(x+w*i/10,y,h,LINE);
    for (int i = 1; i < 4; i++) hline(x,y+h*i/4,w,i == 2 ? LINE2 : LINE);
    for (int b = 0; b < 3; b++) {
        int k = INS_FREQ + 3*b;
        eq[b] = ins_bell(ins_hz(v[k]),ins_db(v[k+1]),ins_q(v[k+2]),g_rate);
        int px = x + (int)((w-1)*v[k]/127);
        vline(px,y,h,b == selected ? ACCENT : DIM);
    }
    for (int i = 0; i < w; i++) {
        float f = ins_hz(127.f*i/(w-1));
        float u = tanf(3.14159265f*fminf(.49f,f/g_rate)), db = 0;
        for (int b = 0; b < 3; b++) {
            float z = (eq[b].g/u - u/eq[b].g)/eq[b].k, a = 1+eq[b].gain;
            db += 10*log10f((z*z+a*a)/(z*z+1));
        }
        int py = y + half - (int)(fmaxf(-1,fminf(1,db/15))*(half-2));
        if (!i) prev = py;
        vline(x+i,prev < py ? prev : py,abs(py-prev)+2,PLAYC);
        prev = py;
    }
    int ty = y+h-text_h(S_SM)-3;
    text(F_SEMI,S_SM,x+4,ty,DIM,"20 Hz"); text_r(F_SEMI,S_SM,x+w-4,ty,DIM,"18 kHz");
}
static void draw_insert(void) {
    if ((unsigned)g_ui.mix_ch >= g_song.track_count) return;
    const Track *tr = &g_song.tr[g_ui.mix_ch];
    const uint8_t *v = tr->insert.v, *path = INS_PATH[v[INS_ORDER]];
    static const char *const units[] = {"EQ", "DRIVE", "COMP"};
    static const char *const names[] = {"Load preset", "Order", "Wet", "Auto gain", "Drive",
        "1   Frequency", "1   Gain", "1   Q", "2   Frequency", "2   Gain", "2   Q",
        "3   Frequency", "3   Gain", "3   Q", "Compressor"};
    SDL_Rect b = g_lay.body;
    int u = g_lay.u, p = g_lay.pad, x = b.x+3*p, y = b.y+3*p, w = b.w-6*p, h = b.h-6*p;
    int left = w*54/100, rx = x+left+2*p, rw = w-left-2*p, k = g_ui.ov_sel-1;
    int step = (int)(atomic_load(&g_play.tick_x1000)/(1000.*STEP_TICKS)+.5);
    int live = atomic_load(&g_play.playing), lanes = 0, active = k >= INS_WET && k != INS_MATCH;
    float effective[INS_COMP];
    for (int j = 0; j < INS_COMP; j++) effective[j] = v[j];
    const Envelope *lane = NULL;
    for (int j = 0; j < INS_LANES; j++) if (tr->iauto[j].n) {
        const Envelope *e = &tr->iauto[j]; lanes++;
        if (e->param == k) lane = e;
        if (live && e->param < INS_COMP) effective[e->param] = env_value(e,atomic_load(&g_play.tick_x1000)*.001);
    }
    char s[96];
    fill(b.x,b.y,b.w,b.h,alpha(BG,210));
    rbox(x-2*p,y-2*p,w+4*p,h+4*p,p,PANEL);
    snprintf(s,sizeof s,"INSERTS   /   %s",tr->name);
    text_fit(F_BOLD,S_MD,x,vcen(S_MD,y,2*u),left-4*u,TEXT,s);
    ins_button(65,x+left-4*u,y,4*u,u*3/2,"Close",DIM);
    int bw = left/3;
    for (int j = 0; j < 3; j++) {
        int xx = x+j*bw, yy = y+2*u;
        rbox(xx,yy,bw-p,2*u,3,BG);
        snprintf(s,sizeof s,"%d  %s",j+1,units[path[j]]);
        text_c(F_BOLD,S_SM,xx+(bw-p)/2,vcen(S_SM,yy,2*u),path[j] == INS_EQ ? PLAYC : path[j] == INS_DYN ? WARN : INFO,s);
        ins_hit(1,xx,yy,bw-p,2*u);
    }
    int gy = y+6*u, ay = y+h*61/100, by = y+h-2*u;
    text(F_BOLD,S_SM,x,vcen(S_SM,y+4*u,2*u),DIM,"PARAMETRIC EQ");
    if (ins_listen >= 0) snprintf(s,sizeof s,"LISTEN   %d",ins_listen+1);
    else snprintf(s,sizeof s,"+/-15 dB");
    text_r(F_SEMI,S_SM,x+left,vcen(S_SM,y+4*u,2*u),ins_listen >= 0 ? WARN : DIM,s);
    ins_plot(x,gy,left,ay-gy-p,effective,insert_band(k));
    snprintf(s,sizeof s,"AUTO   %d/%d    %s",lanes,INS_LANES,lane ? "READ" : active ? "" : "STATIC");
    text(F_SEMI,S_SM,x,vcen(S_SM,ay,2*u),lane ? PLAYC : DIM,s);
    snprintf(s,sizeof s,"%d.%02d",step/16+1,step%16+1);
    text_r(F_BOLD,S_SM,x+left,vcen(S_SM,ay,2*u),TEXT,s);
    int top = ay+2*u, ah = by-top-2*u;
    fill(x,top,left,ah,BG);
    int point = 0;
    if (lane) {
        int first = step/16*16;
        for (int j = 0; j < left; j++) {
            float value = env_value(lane,(first+16.f*j/left)*STEP_TICKS);
            fill(x+j,top+ah-3-(int)(value*(ah-6)/127),1,2,PLAYC);
        }
        for (int j = 0; j < lane->n; j++) {
            int offset = lane->pt[j].t/STEP_TICKS-first;
            if (offset == step%16) point = 1;
            if (offset >= 0 && offset < 16) fill(x+left*offset/16,top+ah-5-lane->pt[j].v*(ah-6)/127,5,5,TEXT);
        }
    } else text_c(F_SEMI,S_SM,x+left/2,vcen(S_SM,top,ah),DIM,active ? "X   Add point at playhead" : "Select a continuous control");
    if (active) vline(x+left*(step%16)/16,top,ah,ACCENT);
    if (!live) {
        ins_button(66,x,by-2*u,3*u,2*u-p,"L2",DIM);
        ins_button(67,x+left-3*u,by-2*u,3*u,2*u-p,"R2",DIM);
    }
    text_c(F_SEMI,S_SM,x+left/2,vcen(S_SM,by-2*u,2*u-p),DIM,live ? "PLAYHEAD" : "STEP   1/16");
    const char *button[] = {"-", "+", k < 0 ? "Apply" : "Reset", point ? "Delete" : "Point", ins_listen >= 0 ? "End" : "Listen"};
    int store = k < 0 && ins_preset >= INS_FACTORY;
    if (store) button[3] = "Store";
    int count = store ? 4 : insert_band(k) >= 0 ? 5 : active ? 4 : 3;
    for (int j = 0; j < count; j++) ins_button(store && j == 3 ? 64 : 60+j,x+left*j/count,by,left/count-p,2*u,button[j],j == 2 ? ACCENT : TEXT);
    for (int i = 0; i <= INS_COUNT; i++) {
        int a = i-1, yy = y+h*i/(INS_COUNT+1), rh = y+h*(i+1)/(INS_COUNT+1)-yy-2;
        int on = a == k, band = insert_band(a), value = a < 0 ? 0 : a == INS_COMP ? tr->p[P_COMP] : v[a];
        if (a < 0) snprintf(s,sizeof s,"%s%s",ins_names[ins_preset],ins_preset >= INS_FACTORY && !g_song.ipreset[ins_preset-INS_FACTORY].used ? " (empty)" : "");
        else if (a == INS_ORDER) snprintf(s,sizeof s,"%d / %d",value+1,INS_ORDERS);
        else if (a == INS_MATCH) snprintf(s,sizeof s,"%s",value ? "On" : "Off");
        else if (a == INS_WET) snprintf(s,sizeof s,"%d%%",(value*100+63)/127);
        else if (band < 0) snprintf(s,sizeof s,"%d",value);
        else if ((a-INS_FREQ)%3 == 0) snprintf(s,sizeof s,"%.0f Hz",ins_hz(value));
        else if ((a-INS_FREQ)%3 == 1) snprintf(s,sizeof s,"%+.1f dB",ins_db(value));
        else snprintf(s,sizeof s,"%.2f",ins_q(value));
        int size = rh >= text_h(S_MD)+3 ? S_MD : S_SM;
        Col c = on ? ACCENT : band >= 0 ? PLAYC : TEXT;
        rbox(rx,yy,rw,rh,3,on ? PANEL2 : BG);
        if (on) frame(rx,yy,rw,rh,2,ACCENT);
        for (int j = 0; j < INS_LANES; j++) if (tr->iauto[j].n && tr->iauto[j].param == a) fill(rx+3,yy+3,3,rh-6,PLAYC);
        text_fit(F_SEMI,size,rx+2*p,vcen(size,yy,rh),rw-5*p-text_w(F_BOLD,size,s),c,names[i]);
        text_r(F_BOLD,size,rx+rw-2*p,vcen(size,yy,rh),on ? ACCENT : TEXT,s);
        ins_hit(i,rx,yy,rw,rh);
    }
}
