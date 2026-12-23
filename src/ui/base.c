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

#define NTHEMES 8
static Theme g_theme;
static int g_theme_id;
static const ThemeDef THEME_DEFS[NTHEMES] = {
    {   /* DAW DARK -- the original daw4all palette */
        0x0E1216, 0x171D23, 0x1E262E, 0x2A333D, 0x38434F, 0xE8EDF2, 0x8A97A4, 0x5B6773,
        0xFF8A1F, 0x4CD964, 0xFFD23F, 0xFF5A5A, 0xFFC933, 0x4EA8FF, 0x4EA8FF, 0x9B7BFF, 0xFF5FA2, 0x5BD46A,
        0x1B2330, 0x8FC3FF, 0x2A1E14, 0xFFB45C,
        { 0xFF8A1F, 0xFFC933, 0x5BD46A, 0x2EC4B6, 0x4EA8FF, 0x9B7BFF, 0xFF5FA2, 0xFF5A5A,
          0xF2B134, 0x8BD450, 0x38C7B0, 0x6AA9FF, 0xB18CFF, 0xFF7AB8, 0xFF9A6A, 0xC7D34B },
        { 0x4EA8FF, 0xFF8A1F, 0x5BD46A, 0x9B7BFF, 0xFF5FA2, 0xFF5A5A, 0x2EC4B6, 0xFFC933 }
    },
    {   /* MIDNIGHT BLUE */
        0x080D18, 0x101828, 0x172338, 0x243550, 0x33496A, 0xE6F0FF, 0x8FA3BF, 0x5A6D8A,
        0x3FA9F5, 0x55E6A5, 0xFFD166, 0xFF5E7A, 0xFFC85A, 0x5FC8FF, 0x5FC8FF, 0x9D8CFF, 0xFF6FB5, 0x4FE0B0,
        0x14213A, 0x9CCFFF, 0x221A10, 0xFFB45C,
        { 0x5FC8FF, 0x3FA9F5, 0x4FE0B0, 0x9D8CFF, 0xFF6FB5, 0xFF5E7A, 0x55E6A5, 0xFFD166,
          0x73B6FF, 0x45D6C2, 0x8C9CFF, 0xFF8FB0, 0xB7A6FF, 0x5FD0E8, 0xFFA36B, 0xD6E06A },
        { 0x5FC8FF, 0x3FA9F5, 0x4FE0B0, 0x9D8CFF, 0xFF6FB5, 0xFF5E7A, 0x55E6A5, 0xFFD166 }
    },
    {   /* FOREST */
        0x0B120E, 0x131F18, 0x1A2B21, 0x294033, 0x3B5848, 0xEAF5EC, 0x93AD9E, 0x5F7969,
        0xC2E85A, 0x62E58A, 0xF2C94C, 0xFF6B6B, 0xE8C547, 0x6FD3FF, 0x6FD3FF, 0xB08CFF, 0xFF7FB0, 0x62E58A,
        0x1A3327, 0xB9F0C0, 0x2B2412, 0xF5CF5A,
        { 0x6FD3FF, 0xC2E85A, 0x62E58A, 0xB08CFF, 0xFF7FB0, 0xFF6B6B, 0x4FD6B8, 0xF2C94C,
          0x9AD45A, 0x8BD450, 0x58C6A8, 0xA6D96A, 0xD0C45A, 0xE8A65A, 0x72C48F, 0xC7D34B },
        { 0x6FD3FF, 0xC2E85A, 0x62E58A, 0xB08CFF, 0xFF7FB0, 0xFF6B6B, 0x4FD6B8, 0xF2C94C }
    },
    {   /* MONO */
        0x0A0A0C, 0x151519, 0x1E1E24, 0x303038, 0x46464F, 0xF2F2F5, 0xA0A0A8, 0x6A6A73,
        0xFFFFFF, 0xD0D0D0, 0xE0E0E0, 0xD0D0D0, 0xB8B8B8, 0xE8E8E8, 0xC0C0C0, 0xA0A0A0, 0xC8C8C8, 0xB8B8B8,
        0x2A2A32, 0xE8E8F0, 0x24242A, 0xD8D8E0,
        { 0xFFFFFF, 0xD8D8D8, 0xB8B8B8, 0x9A9A9A, 0xE0E0E0, 0xC8C8C8, 0xA8A8A8, 0x8C8C8C,
          0xF0F0F0, 0xC0C0C0, 0xA0A0A0, 0x808080, 0xD0D0D0, 0xB0B0B0, 0x909090, 0x707070 },
        { 0xFFFFFF, 0xE0E0E0, 0xC0C0C0, 0xA0A0A0, 0xE8E8E8, 0xC8C8C8, 0xA8A8A8, 0x888888 }
    },
    {   /* SUNSET */
        0x160F12, 0x24171C, 0x322028, 0x4A2E39, 0x644051, 0xFFF0E6, 0xC9A99A, 0x8A6B62,
        0xFF7A45, 0xFFC15A, 0xFFD166, 0xFF4F6D, 0xFFC15A, 0x6FC3FF, 0x6FC3FF, 0xC08CFF, 0xFF6FA8, 0x7FE0A0,
        0x3A1F2A, 0xFFC0A0, 0x2E1E12, 0xFFCF7A,
        { 0xFF7A45, 0xFFC15A, 0x7FE0A0, 0x6FC3FF, 0xC08CFF, 0xFF6FA8, 0xFF4F6D, 0xFF9A6A,
          0xFFD08A, 0xE8A65A, 0xFF8FA8, 0xB18CFF, 0xFFB07A, 0xFF6F9A, 0xD0A0FF, 0xFFC15A },
        { 0xFF7A45, 0xFFC15A, 0x7FE0A0, 0xC08CFF, 0xFF6FA8, 0xFF4F6D, 0x6FC3FF, 0xFFD166 }
    },
    /* 1.25: light themes. Text and lines are dark; the colours are deeper than the dark themes'
     * so channel colours, meters and the accent keep their contrast on a pale background. */
    {   /* DAW LIGHT -- warm paper, daw4all's orange */
        0xEFECE6, 0xFBFAF7, 0xE4E0D8, 0xD3CDC2, 0xB9B1A4, 0x1C2126, 0x535C66, 0x858C94,
        0xD95F00, 0x1E9447, 0xB07F00, 0xD12E2E, 0xB88A00, 0x1D6FC4, 0x1D6FC4, 0x6545CC, 0xC9306F, 0x22924A,
        0xD6E4F5, 0x1A5596, 0xF3DFC8, 0x9A4B08,
        { 0xD95F00, 0xB88A00, 0x22924A, 0x0F8C7E, 0x1D6FC4, 0x6545CC, 0xC9306F, 0xD12E2E,
          0xB07614, 0x4F8F1C, 0x0E8573, 0x3572C9, 0x7E57C8, 0xC24A82, 0xCC5C2E, 0x7F8A15 },
        { 0x1D6FC4, 0xD95F00, 0x22924A, 0x6545CC, 0xC9306F, 0xD12E2E, 0x0F8C7E, 0xB88A00 }
    },
    {   /* PAPER -- cool white, blue accent */
        0xF2F4F7, 0xFFFFFF, 0xE6EAEF, 0xD6DCE3, 0xBCC5CF, 0x121820, 0x4F5A66, 0x87919C,
        0x2563D9, 0x15924F, 0xB58300, 0xD42F45, 0xB88A00, 0x2563D9, 0x0B7FA8, 0x6A44D4, 0xC72E78, 0x15924F,
        0xDCE6F8, 0x1D4FB0, 0xF4E4D2, 0x99500F,
        { 0x2563D9, 0x0B7FA8, 0x15924F, 0x6A44D4, 0xC72E78, 0xD42F45, 0xD9650B, 0xB58300,
          0x3B78E0, 0x0E8C80, 0x5B8F1A, 0x8152D6, 0xD04B86, 0xC45A3A, 0x2F86B8, 0x8A8A14 },
        { 0x2563D9, 0xD9650B, 0x15924F, 0x6A44D4, 0xC72E78, 0xD42F45, 0x0B7FA8, 0xB58300 }
    },
    {   /* DAYLIGHT -- the most contrast, for playing outdoors */
        0xFFFFFF, 0xF1F1F1, 0xE2E2E2, 0xBDBDBD, 0x8E8E8E, 0x000000, 0x2E2E2E, 0x5E5E5E,
        0xC94A00, 0x087A33, 0x8F6500, 0xB80F1F, 0x946C00, 0x0050B3, 0x0050B3, 0x4B23B8, 0xA8135A, 0x087A33,
        0xCFE0FF, 0x003C8F, 0xFFE0C2, 0x7A3400,
        { 0xC94A00, 0x8F6500, 0x087A33, 0x006B60, 0x0050B3, 0x4B23B8, 0xA8135A, 0xB80F1F,
          0x8F5A00, 0x3A6B0A, 0x006B5A, 0x1A55A8, 0x5E3AA8, 0x9E2A62, 0xA8401A, 0x5F6800 },
        { 0x0050B3, 0xC94A00, 0x087A33, 0x4B23B8, 0xA8135A, 0xB80F1F, 0x006B60, 0x8F6500 }
    }
};
static const char *THEME_NAME[NTHEMES] = { "DAW DARK", "MIDNIGHT", "FOREST", "MONO", "SUNSET", "DAW LIGHT", "PAPER", "DAYLIGHT" };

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
int theme_count(void) { return NTHEMES; }
const char *theme_name(int id) { return id >= 0 && id < NTHEMES ? THEME_NAME[id] : THEME_NAME[0]; }

static Col mixc(Col a, Col b, float t) {
    return (Col){ (Uint8)(a.r + (b.r - a.r) * t), (Uint8)(a.g + (b.g - a.g) * t),
                  (Uint8)(a.b + (b.b - a.b) * t), 255 };
}
static Col alpha(Col c, int a) { c.a = (Uint8)a; return c; }

/* ---- primitives -------------------------------------------------------------- */
static void col(Col c) { SDL_SetRenderDrawColor(R, c.r, c.g, c.b, c.a); }
static void fill(int x, int y, int w, int h, Col c) {
    if (w <= 0 || h <= 0) return;
    col(c); SDL_RenderFillRect(R, &(SDL_Rect){ x, y, w, h });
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
static void geo_flush(void) {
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
    unsigned char *bmp = calloc((size_t)g_atlas_w * g_atlas_h, 1);
    if (!bmp) return -1;
    stbtt_pack_context pc;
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
            if (!stbtt_PackFontRanges(&pc, data[f], 0, rg, 5)) d4a_log("ui: font atlas full (font %d size %d)", f, s);
        }
    }
    stbtt_PackEnd(&pc);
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
    if (!g_tn) return;
    if (!g_ti[5]) for (int i = 0; i < TQ_MAX; i++) {
        int v = i * 4, *ix = g_ti + i * 6;
        ix[0] = v; ix[1] = v + 1; ix[2] = v + 2; ix[3] = v + 2; ix[4] = v + 1; ix[5] = v + 3;
    }
    SDL_RenderGeometry(R, g_atlas, g_tv, g_tn * 4, g_ti, g_tn * 6);
    g_tn = 0;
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
void layout_compute(int w, int h) {
    g_lay.W = w; g_lay.H = h;
    int m = w < h * 5 / 4 ? w : h * 5 / 4;
    int divisor = g_ui_config.desktop_layout ? 32 : 36;
    if (g_ui_config.scale == UI_SCALE_COMPACT) divisor += 4;
    else if (g_ui_config.scale == UI_SCALE_COMFORTABLE) divisor -= 3;
    g_lay.u = m / divisor < 10 ? 10 : m / divisor;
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
}

int ui_init(SDL_Renderer *r) {
    R = r;
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
    theme_set(0);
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
