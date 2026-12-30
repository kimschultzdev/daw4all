/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* Part of ui.c (included there, in order: not compiled on its own). */
extern const unsigned char font_semibold[], font_bold[];

Layout g_lay;
UI g_ui;
const char *TAB_NAME[NTABS] = { "ARRANGE", "ROLL/CUT", "SYNTH", "GEN", "MATRIX", "MIX", "PERFORM" };

static SDL_Renderer *R;

/* ---- colours and themes ---------------------------------------------------- */
typedef struct { Uint8 r, g, b, a; } Col;
#define RGB(h) ((Col){ (h) >> 16 & 255, (h) >> 8 & 255, (h) & 255, 255 })

typedef struct {
    uint32_t bg, panel, panel2, line, line2, text, dim, faint, accent, play;
    uint32_t warn, rec, mute, solo, info, purple, pink, green;
    uint32_t edit_bg, edit_fg, proj_bg, proj_fg;
    uint32_t track[16], cat[NCATS];
} ThemeDef;
typedef struct {
    Col bg, panel, panel2, line, line2, text, dim, faint, accent, play;
    Col warn, rec, mute, solo, info, purple, pink, green;
    Col edit_bg, edit_fg, proj_bg, proj_fg;
    Col track[16], cat[NCATS];
} Theme;

static Theme g_theme;
static int g_theme_id;
#include "themes.h"            /* the palettes: themes.json, tools/themes.py */

#define BG      (g_theme.bg)
#define PANEL   (g_theme.panel)
#define PANEL2  (g_theme.panel2)
#define LINE    (g_theme.line)
#define LINE2   (g_theme.line2)
#define TEXT    (g_theme.text)
#define DIM     (g_theme.dim)
#define FAINT   (g_theme.faint)
#define ACCENT  (g_theme.accent)
#define PLAYC   (g_theme.play)
#define WARN    (g_theme.warn)
#define RECC    (g_theme.rec)
#define MUTEC   (g_theme.mute)
#define SOLOC   (g_theme.solo)
#define INFO    (g_theme.info)
#define PURPLE  (g_theme.purple)
#define PINK    (g_theme.pink)
#define GREEN   (g_theme.green)
#define TRACKC  (g_theme.track)
static Col CATC[NCATS];

static void theme_apply(void) {
    const ThemeDef *d = &THEME_DEFS[g_theme_id];
    g_theme.bg = RGB(d->bg); g_theme.panel = RGB(d->panel); g_theme.panel2 = RGB(d->panel2);
    g_theme.line = RGB(d->line); g_theme.line2 = RGB(d->line2); g_theme.text = RGB(d->text);
    g_theme.dim = RGB(d->dim); g_theme.faint = RGB(d->faint); g_theme.accent = RGB(d->accent); g_theme.play = RGB(d->play);
    g_theme.warn = RGB(d->warn); g_theme.rec = RGB(d->rec); g_theme.mute = RGB(d->mute); g_theme.solo = RGB(d->solo);
    g_theme.info = RGB(d->info); g_theme.purple = RGB(d->purple); g_theme.pink = RGB(d->pink); g_theme.green = RGB(d->green);
    g_theme.edit_bg = RGB(d->edit_bg); g_theme.edit_fg = RGB(d->edit_fg);
    g_theme.proj_bg = RGB(d->proj_bg); g_theme.proj_fg = RGB(d->proj_fg);
    for (int i = 0; i < 16; i++) g_theme.track[i] = RGB(d->track[i]);
    for (int i = 0; i < NCATS; i++) { g_theme.cat[i] = RGB(d->cat[i]); CATC[i] = g_theme.cat[i]; }
    CATC[CAT_SA] = g_theme.track[3];
}
void theme_set(int id) {
    if (id < 0 || id >= NTHEMES) id = 0;
    g_theme_id = id; theme_apply(); g_ui.dirty = 1;
}
int theme_current(void) { return g_theme_id; }
int theme_next(int id, int d) {              /* the one after it in SETTINGS */
    int at = 0;
    for (int i = 0; i < NTHEMES; i++) if (THEME_ORDER[i] == id) at = i;
    return THEME_ORDER[(at + d + NTHEMES) % NTHEMES];
}
int theme_count(void) { return NTHEMES; }
const char *theme_name(int id) { return id >= 0 && id < NTHEMES ? THEME_NAME[id] : THEME_NAME[0]; }

static Col mixc(Col a, Col b, float t) {
    return (Col){ (Uint8)(a.r + (b.r - a.r) * t), (Uint8)(a.g + (b.g - a.g) * t),
                  (Uint8)(a.b + (b.b - a.b) * t), 255 };
}
static Col alpha(Col c, int a) { c.a = (Uint8)a; return c; }

/* ---- primitives -------------------------------------------------------------- */
static void col(Col c) { SDL_SetRenderDrawColor(R, c.r, c.g, c.b, c.a); }
/* Plain rectangles are what most of a page is made of, up to 3500 of them: they are collected and sent
 * to the renderer in one go. The order of things stays: whatever was filled so far goes out before any
 * other geometry, text or clipping (geo_flush, text_flush). */
#define FQ_MAX 2048
static SDL_Vertex g_fv[FQ_MAX * 4]; static int g_fi[FQ_MAX * 6], g_fn;
static void fill_flush(void) {
    if (!g_fn) return;
    if (!g_fi[5]) for (int i = 0; i < FQ_MAX; i++) { int v = i * 4, *ix = g_fi + i * 6; ix[0] = v; ix[1] = v + 1; ix[2] = v + 2; ix[3] = v; ix[4] = v + 2; ix[5] = v + 3; }
    SDL_RenderGeometry(R, NULL, g_fv, g_fn * 4, g_fi, g_fn * 6);
    g_fn = 0;
}
static void fill(int x, int y, int w, int h, Col c) {
    if (w <= 0 || h <= 0) return;
    if (g_fn == FQ_MAX) fill_flush();
    SDL_Vertex *v = &g_fv[4 * g_fn++];
    const float x0 = (float)x, y0 = (float)y, x1 = (float)(x + w), y1 = (float)(y + h);
    const SDL_Color k = { c.r, c.g, c.b, c.a };
    v[0].position.x = x0; v[0].position.y = y0; v[0].color = k; v[1].position.x = x1; v[1].position.y = y0; v[1].color = k;
    v[2].position.x = x1; v[2].position.y = y1; v[2].color = k; v[3].position.x = x0; v[3].position.y = y1; v[3].color = k;
}
static void frame(int x, int y, int w, int h, int t, Col c) {
    fill(x, y, w, t, c); fill(x, y + h - t, w, t, c);
    fill(x, y + t, t, h - 2 * t, c); fill(x + w - t, y + t, t, h - 2 * t, c);
}
/* rounded box: three rects with the corners cut (r <= ~6 looks round at these sizes) */
static void rbox(int x, int y, int w, int h, int r, Col c) {
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r < 2) { fill(x, y, w, h, c); return; }
    int k = r / 3 + 1;                 /* outer cut, a third of the radius */
    fill(x + r, y, w - 2 * r, h, c);
    fill(x, y + r, r, h - 2 * r, c); fill(x + w - r, y + r, r, h - 2 * r, c);
    fill(x + k, y + k, r - k, r - k, c); fill(x + w - r, y + k, r - k, r - k, c);
    fill(x + k, y + h - r, r - k, r - k, c); fill(x + w - r, y + h - r, r - k, r - k, c);
    fill(x + r / 2 - (k > 1), y + 1, r - r / 2 + 1, r, c); fill(x + w - r, y + 1, r - r / 2 + 1, r, c);
    fill(x + r / 2 - (k > 1), y + h - r - 1, r - r / 2 + 1, r, c); fill(x + w - r, y + h - r - 1, r - r / 2 + 1, r, c);
    fill(x + 1, y + r / 2, r, r - r / 2, c); fill(x + w - r - 1, y + r / 2, r, r - r / 2, c);
    fill(x + 1, y + h - r, r, r - r / 2, c); fill(x + w - r - 1, y + h - r, r, r - r / 2, c);
}
static void vline(int x, int y, int h, Col c) { fill(x, y, 1, h, c); }
static void hline(int x, int y, int w, Col c) { fill(x, y, w, 1, c); }

/* untextured triangles (rings, knobs), batched, flushed before text */
#define GV_MAX 6144
static SDL_Vertex g_gv[GV_MAX];
static int g_gn;
static SDL_Rect g_clip; static int g_clipped;                /* the page being drawn, in a split view */
static void geo_flush(void) {
    fill_flush();
    if (g_gn) SDL_RenderGeometry(R, NULL, g_gv, g_gn, NULL, 0);
    g_gn = 0;
}
static void tri(float x0, float y0, float x1, float y1, float x2, float y2, Col c) {
    if (g_gn + 3 > GV_MAX) geo_flush();
    SDL_Color k = { c.r, c.g, c.b, c.a };
    g_gv[g_gn++] = (SDL_Vertex){ { x0, y0 }, k, { 0, 0 } };
    g_gv[g_gn++] = (SDL_Vertex){ { x1, y1 }, k, { 0, 0 } };
    g_gv[g_gn++] = (SDL_Vertex){ { x2, y2 }, k, { 0, 0 } };
}
/* ring segment from angle a0 to a1 (radians, 0 = up, clockwise) */
static void arc(float cx, float cy, float r, float th, float a0, float a1, Col c) {
    int n = (int)(fabsf(a1 - a0) * r / 6) + 2;
    if (n > 64) n = 64;
    float ri = r - th;
    for (int i = 0; i < n; i++) {
        float t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
        float s0 = sinf(t0), c0 = -cosf(t0), s1 = sinf(t1), c1 = -cosf(t1);
        tri(cx + s0 * r, cy + c0 * r, cx + s1 * r, cy + c1 * r, cx + s0 * ri, cy + c0 * ri, c);
        tri(cx + s1 * r, cy + c1 * r, cx + s1 * ri, cy + c1 * ri, cx + s0 * ri, cy + c0 * ri, c);
    }
}
static void disc(float cx, float cy, float r, Col c) {
    int n = (int)(r * 0.8f) + 8;
    if (n > 48) n = 48;
    for (int i = 0; i < n; i++) {
        float t0 = 6.2831853f * i / n, t1 = 6.2831853f * (i + 1) / n;
        tri(cx, cy, cx + sinf(t0) * r, cy - cosf(t0) * r, cx + sinf(t1) * r, cy - cosf(t1) * r, c);
    }
}

/* ---- fonts ------------------------------------------------------------------- */
enum { F_SEMI, F_BOLD, NFONTS };
enum { S_SM, S_MD, S_LG, S_XL, NSIZES };
static int g_size_px[NSIZES];
typedef struct {
    stbtt_packedchar latin[224], dash[2], ell[1], arrows[6], shapes[15];
    float ascent;
    int has_arrows, has_shapes;
} FontSize;
static FontSize g_fs[NFONTS][NSIZES];
static SDL_Texture *g_atlas;
static int g_atlas_w, g_atlas_h;

static unsigned utf8_next(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    unsigned c = *p++;
    if (c >= 0xF0 && p[0] && p[1] && p[2]) { c = (c & 7) << 18 | (p[0] & 63) << 12 | (p[1] & 63) << 6 | (p[2] & 63); p += 3; }
    else if (c >= 0xE0 && p[0] && p[1]) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; }
    else if (c >= 0xC0 && p[0]) { c = (c & 31) << 6 | (p[0] & 63); p += 1; }
    *s = (const char *)p;
    return c;
}
static stbtt_packedchar *glyph(FontSize *fs, unsigned cp) {
    if (cp >= 32 && cp < 256) return &fs->latin[cp - 32];
    if (cp == 0x2026) return &fs->ell[0];
    if (cp == 0x2013 || cp == 0x2014) return &fs->dash[cp - 0x2013];
    if (cp >= 0x2190 && cp <= 0x2195 && fs->has_arrows) return &fs->arrows[cp - 0x2190];
    if (cp >= 0x25B2 && cp <= 0x25C0 && fs->has_shapes) return &fs->shapes[cp - 0x25B2];
    return &fs->latin['?' - 32];
}

static int font_init(void) {
    int u = g_lay.u;
    g_size_px[S_SM] = u * 3 / 4 < 12 ? 12 : u * 3 / 4;
    g_size_px[S_MD] = u * 9 / 10 < 13 ? 13 : u * 9 / 10;
    g_size_px[S_LG] = u * 115 / 100;
    g_size_px[S_XL] = u * 3 / 2;
    int sum = 0;
    for (int s = 0; s < NSIZES; s++) sum += g_size_px[s];
    g_atlas_w = 1024; g_atlas_h = sum <= 90 ? 512 : sum <= 180 ? 1024 : 2048;
    if (sum > 180) g_atlas_w = 2048;
    if (D4A_CONSOLE && sum > 110) g_atlas_w = g_atlas_h = 2048;   /* docked, 1920x1080: the largest size fell out of 1024x1024 */
    unsigned char *bmp; stbtt_pack_context pc; int full;
again:                                                          /* a guess: when a glyph finds no room, the next size up */
    full = 0;
    bmp = calloc((size_t)g_atlas_w * g_atlas_h, 1);
    if (!bmp) return -1;
    if (!stbtt_PackBegin(&pc, bmp, g_atlas_w, g_atlas_h, 0, 1, NULL)) { free(bmp); return -1; }
    stbtt_PackSetOversampling(&pc, 2, 1);
    const unsigned char *data[NFONTS] = { font_semibold, font_bold };
    for (int f = 0; f < NFONTS; f++) {
        stbtt_fontinfo info;
        stbtt_InitFont(&info, data[f], stbtt_GetFontOffsetForIndex(data[f], 0));
        int asc, desc, gap; stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
        for (int s = 0; s < NSIZES; s++) {
            FontSize *fs = &g_fs[f][s];
            float px = (float)g_size_px[s];
            fs->ascent = asc * stbtt_ScaleForPixelHeight(&info, px);
            fs->has_arrows = stbtt_FindGlyphIndex(&info, 0x2190) != 0;
            fs->has_shapes = stbtt_FindGlyphIndex(&info, 0x25B2) != 0;
            stbtt_pack_range rg[5] = {
                { px, 32, NULL, 224, fs->latin, 0, 0 }, { px, 0x2026, NULL, 1, fs->ell, 0, 0 },
                { px, 0x2013, NULL, 2, fs->dash, 0, 0 },
                { px, 0x2190, NULL, 6, fs->arrows, 0, 0 }, { px, 0x25B2, NULL, 15, fs->shapes, 0, 0 } };
            if (!stbtt_PackFontRanges(&pc, data[f], 0, rg, 5)) full = 1;
        }
    }
    stbtt_PackEnd(&pc);
    if (full && g_atlas_h < 4096) { if (g_atlas_h < g_atlas_w) g_atlas_h *= 2; else if (g_atlas_w < 2048) g_atlas_w *= 2; else g_atlas_h *= 2; free(bmp); goto again; }
    if (full) d4a_log("ui: the font does not fit into %d x %d", g_atlas_w, g_atlas_h);
    Uint32 *px = malloc((size_t)g_atlas_w * g_atlas_h * 4);
    if (!px) { free(bmp); return -1; }
    for (int i = 0; i < g_atlas_w * g_atlas_h; i++) px[i] = ((Uint32)bmp[i] << 24) | 0xFFFFFF;
    free(bmp);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    if (g_atlas) SDL_DestroyTexture(g_atlas);
    g_atlas = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, g_atlas_w, g_atlas_h);
    if (g_atlas) {
        SDL_UpdateTexture(g_atlas, NULL, px, g_atlas_w * 4);
        SDL_SetTextureBlendMode(g_atlas, SDL_BLENDMODE_BLEND);
    }
    free(px);
    return g_atlas ? 0 : -1;
}

/* batched text: one geometry call per frame */
#define TQ_MAX 3072
static SDL_Vertex g_tv[TQ_MAX * 4];
static int g_ti[TQ_MAX * 6];
static int g_tn;
static void text_flush(void) {
    fill_flush();
    if (!g_tn) return;
    if (!g_ti[5]) for (int i = 0; i < TQ_MAX; i++) {
        int v = i * 4, *ix = g_ti + i * 6;
        ix[0] = v; ix[1] = v + 1; ix[2] = v + 2; ix[3] = v + 2; ix[4] = v + 1; ix[5] = v + 3;
    }
    SDL_RenderGeometry(R, g_atlas, g_tv, g_tn * 4, g_ti, g_tn * 6);
    g_tn = 0;
}
/* clip to r inside the page, NULL = the page */
static void clip_to(const SDL_Rect *r) {
    geo_flush(); text_flush();
    SDL_Rect q; if (r && g_clipped) { if (!SDL_IntersectRect(r, &g_clip, &q)) q = (SDL_Rect){ g_clip.x, g_clip.y, 1, 0 }; r = &q; }
    SDL_RenderSetClipRect(R, r ? r : g_clipped ? &g_clip : NULL);
}
static float text_w(int f, int s, const char *t) {
    FontSize *fs = &g_fs[f][s];
    float w = 0;
    while (*t) w += glyph(fs, utf8_next(&t))->xadvance;
    return w;
}
static int text_h(int s) { return g_size_px[s]; }
static float text(int f, int s, float x, float y, Col c, const char *t) {
    FontSize *fs = &g_fs[f][s];
    float x0 = x, base = y + fs->ascent;
    float iu = 1.f / g_atlas_w, iv = 1.f / g_atlas_h;
    SDL_Color vc = { c.r, c.g, c.b, c.a };
    x = floorf(x); base = floorf(base + 0.5f);
    while (*t) {
        stbtt_packedchar *g = glyph(fs, utf8_next(&t));
        if (g->x1 > g->x0 && g->y1 > g->y0) {
            if (g_tn == TQ_MAX) text_flush();
            SDL_Vertex *v = g_tv + g_tn * 4;
            float l = x + g->xoff, tp = base + g->yoff, r = x + g->xoff2, b = base + g->yoff2;
            float u0 = g->x0 * iu, v0 = g->y0 * iv, u1 = g->x1 * iu, v1 = g->y1 * iv;
            v[0] = (SDL_Vertex){ { l, tp }, vc, { u0, v0 } };
            v[1] = (SDL_Vertex){ { r, tp }, vc, { u1, v0 } };
            v[2] = (SDL_Vertex){ { l, b }, vc, { u0, v1 } };
            v[3] = (SDL_Vertex){ { r, b }, vc, { u1, v1 } };
            g_tn++;
        }
        x += g->xadvance;
    }
    return x - x0;
}
static void text_c(int f, int s, float xc, float y, Col c, const char *t) { text(f, s, xc - text_w(f, s, t) / 2, y, c, t); }
static void text_r(int f, int s, float xr, float y, Col c, const char *t) { text(f, s, xr - text_w(f, s, t), y, c, t); }
/* vertically centred in a box of height h starting at y */
static float vcen(int s, int y, int h) { return y + (h - text_h(s)) / 2.f - text_h(s) * 0.06f; }
static void text_fit(int f, int s, float x, float y, float maxw, Col c, const char *t) {
    if (text_w(f, s, t) <= maxw) { text(f, s, x, y, c, t); return; }
    char buf[128]; size_t n = strlen(t);
    if (n > sizeof buf - 4) n = sizeof buf - 4;
    memcpy(buf, t, n); buf[n] = 0;
    while (n > 0) {
        n--; while (n > 0 && ((unsigned char)buf[n] & 0xC0) == 0x80) n--;
        memcpy(buf + n, "\xE2\x80\xA6", 4);
        if (text_w(f, s, buf) <= maxw) break;
    }
    text(f, s, x, y, c, buf);
}

/* ---- layout grid ---------------------------------------------------------------- */
/* The unit everything is drawn in. At 100 % the shorter side is 36 of them, as on the handhelds; UI SIZE
 * makes it smaller (more on the screen) or bigger, as far as it stays legible and the pages fit. */
static int ui_unit(int w, int h, int size) {
    int m = w < h * 5 / 4 ? w : h * 5 / 4, u = m * size / ((g_ui_config.desktop_layout ? 32 : 36) * 100), most = w / 28 < h * 10 / 264 ? w / 28 : h * 10 / 264;
    if (u > most) u = most;
    return u < 10 ? 10 : u;
}
/* the next UI SIZE in direction d that changes anything on this screen */
int ui_size_step(int d) {
    int now = ui_unit(g_lay.W, g_lay.H, g_ui_config.size), best = g_ui_config.size;
    for (int s = (d > 0 ? g_ui_config.size / 5 + 1 : (g_ui_config.size + 4) / 5 - 1) * 5; s >= UI_SIZE_MIN && s <= UI_SIZE_MAX; s += d > 0 ? 5 : -5)
        if (ui_unit(g_lay.W, g_lay.H, s) != now) { best = s; break; }
    return best;
}
void layout_compute(int w, int h) {
    g_lay.W = w; g_lay.H = h;
    g_lay.u = ui_unit(w, h, g_ui_config.size);
    int u = g_lay.u;
    g_lay.pad = u / 4 < 2 ? 2 : u / 4;
    g_lay.top_h = u * 2;
    g_lay.hint_h = u * 8 / 5;
    g_lay.desktop_mode = g_ui_config.desktop_layout && w >= 1000 && h >= 600;
    g_lay.body = (SDL_Rect){ 0, g_lay.top_h, w, h - g_lay.top_h - g_lay.hint_h };
    g_lay.desktop_panel = (SDL_Rect){ 0, 0, 0, 0 };
    if (g_lay.desktop_mode) {
        int rail = w * 27 / 100;
        if (rail < u * 11) rail = u * 11;
        g_lay.desktop_panel = (SDL_Rect){ w - rail, g_lay.top_h, rail, g_lay.body.h };
        g_lay.body.w -= rail + g_lay.pad;
    }
    /* two pages at once when both fit: ARRANGE or PERFORM above, the page being worked on below */
    SDL_Rect f = g_lay.full = g_lay.body;
    g_lay.split = g_ui_config.split == 0 && f.h >= u * 50 && f.w >= u * 44;
    int hh = f.h * 44 / 100;
    g_lay.pane[0] = (SDL_Rect){ f.x, f.y, f.w, hh }; g_lay.pane[1] = (SDL_Rect){ f.x, f.y + hh + 3, f.w, f.h - hh - 3 };
}

int ui_init(SDL_Renderer *r) {
    R = r;
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
    theme_set(g_theme_id);                   /* also after a resize: keep it */
    if (g_ui.zoom == 0) g_ui.zoom = 2;
    return font_init();
}

void ui_relayout(void) {
    layout_compute(g_lay.W, g_lay.H);
    font_init();
    g_ui.dirty = 1;
}

void ui_toast(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vsnprintf(g_ui.toast, sizeof g_ui.toast, fmt, ap);
    va_end(ap);
    g_ui.toast_until = now_seconds() + 2.5;
    g_ui.dirty = 1;
}

/* 1.25: which stick axis turns a knob: "L" or "R" and a small double arrow, sideways (axis 0, 2)
 * or up/down (1, 3). Drawn centred on (cx, y); returns its width. */
static int axis_tag(int cx, int y, int axis, Col c) {
    if (axis < 0 || axis > 3) return 0;
    int h = text_h(S_SM), lw = (int)text_w(F_BOLD, S_SM, "L"), aw = h * 3 / 4, g = h / 6 + 1;
    int w = lw + g + aw, x = cx - w / 2;
    text(F_BOLD, S_SM, x, y, c, axis < 2 ? "L" : "R");
    float ax = x + lw + g, my = y + h * 0.52f, hd = h * 0.22f + 1;
    if (axis % 2 == 0) {                       /* sideways */
        fill((int)(ax + hd), (int)my - 1, aw - (int)(2 * hd), 2, c);
        tri(ax, my, ax + hd, my - hd, ax + hd, my + hd, c);
        tri(ax + aw, my, ax + aw - hd, my - hd, ax + aw - hd, my + hd, c);
    } else {                                   /* up / down */
        float mx = ax + aw / 2.f, y0 = y + h * 0.12f, y1 = y + h * 0.92f;
        fill((int)mx - 1, (int)(y0 + hd), 2, (int)(y1 - y0 - 2 * hd), c);
        tri(mx, y0, mx - hd, y0 + hd, mx + hd, y0 + hd, c);
        tri(mx, y1, mx - hd, y1 - hd, mx + hd, y1 - hd, c);
    }
    return w;
}
