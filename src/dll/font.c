/* 文字の描画と幅: ゲームの Font::Draw (0x411e4d) と Font::Width (0x4129c4) を置き換える。
   元の処理（§ と % の色指定、\n の改行、字の代わりの絵、影）をそのまま写し、
   Shift_JIS の 2 バイト文字を日本語の字形で描く。 */
#include "dhjp.h"
#include <string.h>

/* ---- 日本語の字形（build/glyphs.bin, tools/make_font.py が作る） ----
   'DHJF' u32 nsets; 各組: u16 cw, u16 ch, u16 adv, i16 yoff, u32 n, u16 code[n], 4bit 濃さ [n][ch][(cw+1)/2] */
typedef struct { int cw, ch, adv, yoff, n, bpr; const uint16_t *code; const uint8_t *bits; } GSet;
static GSet g_set[8];
static int g_nset;

/* 訳の半角カナは差分ファイルで外字の 0xF040-0xF07E に置き換えてある（0xA1-0xDF は西欧の字と重なるため） */
#define HALF_LEAD 0xF0
int sjis_lead(int c) { return (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC); }
int sjis_trail(int c) { return c >= 0x40 && c <= 0xFC && c != 0x7F; }

static void glyphs_load(void)
{
    DWORD sz; const uint8_t *p = res_get(2, &sz), *e;
    int i;
    if (!p || sz < 8 || memcmp(p, "DHJF", 4)) return;
    e = p + sz;
    g_nset = *(uint32_t *)(p + 4); p += 8;
    if (g_nset > 8) g_nset = 8;
    for (i = 0; i < g_nset; i++) {
        GSet *s = &g_set[i];
        s->cw = *(uint16_t *)p; s->ch = *(uint16_t *)(p + 2); s->adv = *(uint16_t *)(p + 4); s->yoff = *(int16_t *)(p + 6);
        s->n = *(uint32_t *)(p + 8); p += 12;
        s->bpr = (s->cw + 1) / 2;
        s->code = (const uint16_t *)p; p += s->n * 2;
        if (s->n & 1) p += 2;
        s->bits = p; p += s->n * s->ch * s->bpr;
        if (p > e) { g_nset = i; break; }
    }
}

/* 行の高さに合う字形の組 */
static GSet *set_for(Font *f)
{
    int i; GSet *best = 0;
    if (!g_nset) return 0;
    for (i = 0; i < g_nset; i++)
        if (g_set[i].ch <= f->lineh + 1 && (!best || g_set[i].ch > best->ch)) best = &g_set[i];
    return best ? best : &g_set[0];
}

static const uint8_t *find_glyph(GSet *s, int code)
{
    int lo = 0, hi = s->n - 1;
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        if (s->code[m] == code) return s->bits + (size_t)m * s->ch * s->bpr;
        if (s->code[m] < code) lo = m + 1; else hi = m - 1;
    }
    return 0;
}

/* ---- ゲーム側の関数と形 ---- */
typedef struct Surf Surf;
typedef uint8_t *(__fastcall *LockFn)(Surf *s, void *edx);
typedef void (__fastcall *UnlockFn)(Surf *s, void *edx);
struct Surf { void **vt; int pad[2]; int bpp; int pad2[2]; int pitch; };   /* +0xc bpp(バイト), +0x18 ピッチ */
typedef uint16_t (__fastcall *RgbFn)(void *t, void *edx, int r, int g, int b);
#define RGB_OBJ (*(void **)0xbd1ba8)
#define RGB_FN ((RgbFn)0x584270)
#define FMT555 (*(int *)0x857744)       /* 0 = 565, 1 = 555 */
typedef void (__fastcall *IconSetFn)(void *icon, void *edx, Surf *s);
#define ICON_SET ((IconSetFn)0x415d30)
typedef void (__fastcall *IconDrawFn)(void *icon, void *edx, int x, int y);
typedef void (__fastcall *IconDoneFn)(void *icon, void *edx, int a);

static uint16_t rgb(int r, int g, int b) { return RGB_FN(RGB_OBJ, 0, r, g, b); }

static int gw(Font *f, int c) { Glyph *g = f->glyph[c]; return g ? g->w : f->defw; }

static uint16_t blend(uint16_t d, uint16_t s, int a)   /* a: 0..16 */
{
    if (a >= 16) return s;
    if (FMT555) {
        int r = ((d >> 10) & 31) + ((((s >> 10) & 31) - ((d >> 10) & 31)) * a >> 4);
        int g = ((d >> 5) & 31) + ((((s >> 5) & 31) - ((d >> 5) & 31)) * a >> 4);
        int b = (d & 31) + (((s & 31) - (d & 31)) * a >> 4);
        return (uint16_t)((r << 10) | (g << 5) | b);
    } else {
        int r = ((d >> 11) & 31) + ((((s >> 11) & 31) - ((d >> 11) & 31)) * a >> 4);
        int g = ((d >> 5) & 63) + ((((s >> 5) & 63) - ((d >> 5) & 63)) * a >> 4);
        int b = (d & 31) + (((s & 31) - (d & 31)) * a >> 4);
        return (uint16_t)((r << 11) | (g << 5) | b);
    }
}

/* 日本語 1 字を描く（16 ビット面だけ。8 ビット面は色番号 1 で塗る） */
static void draw_jp(Font *f, GSet *gs, int code, uint8_t *base, int bpp, int ppl, int x, int y0, int yrow, RECT *clip, uint16_t col)
{
    const uint8_t *b = find_glyph(gs, code);
    int r, c, top = gs->yoff + (f->lineh - gs->ch) / 2;
    if (top < 0) top = 0;
    if (!b) return;
    for (r = 0; r < gs->ch; r++) {
        int yy = y0 + top + r;          /* 画面の y */
        if (yy < clip->top || yy >= clip->bottom) continue;
        for (c = 0; c < gs->cw; c++) {
            int v = (b[r * gs->bpr + (c >> 1)] >> ((c & 1) ? 0 : 4)) & 15, xx = x + c;
            if (!v || xx < clip->left || xx >= clip->right) continue;
            if (bpp == 2) {
                uint16_t *p = (uint16_t *)base + (yrow + top + r) * ppl + xx;
                if (f->shadow && v >= 8 && xx + 1 < clip->right && yy + 1 < clip->bottom) p[ppl + 1] = 0;
                *p = blend(*p, col, v + 1);
            } else if (v >= 8) {
                base[(yrow + top + r) * ppl + xx] = 1;
            }
        }
    }
}

/* Font::Draw(str, x, y, clip, surface, color) → 右端の x */
static int __fastcall my_draw(Font *f, void *edx, const uint8_t *s, int x, int y, RECT *clip, Surf *surf, uint32_t color32)
{
    int bpp, ppl, x0, rowpix;
    uint8_t *base;
    uint16_t color = (uint16_t)color32, defcol = color;
    GSet *gs;
    if (!s) return 0;
    bpp = surf->bpp; ppl = surf->pitch / bpp;
    base = ((LockFn)surf->vt[2])(surf, 0);
    rowpix = y * ppl;                   /* base からの行の先頭（画素） */
    x0 = x;
    gs = set_for(f);
    for (;;) {
        int c = *s++;
        Glyph *g;
        if (!c) break;
        /* 日本語（Shift_JIS の 2 バイト） */
        if (sjis_lead(c)) {
            if (sjis_trail(*s)) {
                int code = (c << 8) | *s++;
                if (gs) {
                    int adv = c == HALF_LEAD ? (gs->adv + 1) / 2 : gs->adv;   /* 半角カナは半分の幅 */
                    if (x + adv <= clip->right && y <= clip->bottom - f->lineh && y >= clip->top && x >= clip->left)
                        draw_jp(f, gs, code, base, bpp, ppl, x, y, rowpix / ppl, clip, color);
                    x += adv;
                } else x += gw(f, c) + gw(f, code & 255);
                continue;
            }
            if (!*s) break;             /* 切れた先行バイトは描かない */
        }
        if (!f->glyph[c]) continue;
        switch (c) {
        case 0x20: case 0xA0:
            x += gw(f, 0x20);
            continue;
        case 0x0A: case 0x0D:
        newline:
            x = x0; y += f->lineh;
            if (*s == 0x0A || *s == 0x0D) s++;
            rowpix += ppl * f->lineh;
            continue;
        case 0xA7: {                    /* § 色 */
            int n = *s, r = -1, gg = 0, b = 0;
            switch (n) {
            case 'Y': r = 0xd0; gg = 0xe8; b = 0xf8; break;
            case 'W': r = 0xff; gg = 0xff; b = 0xff; break;
            case 'Z': r = 0; gg = 0; b = 0; break;
            case 'G': r = 0; gg = 0x64; b = 0; break;
            case 'R': r = 0xf0; gg = 0; b = 0; break;
            case 'N': r = 0xff; gg = 0x64; b = 0x64; break;
            case 'M': r = 0x64; gg = 0xff; b = 0x64; break;
            case 'A': r = 0; gg = 0x40; b = 0; break;
            case 'B': r = 0; gg = 0; b = 0xc0; break;
            case 'C': r = 0x80; gg = 0; b = 0; break;
            case 'D': r = 0xff; gg = 0xff; b = 0; break;
            case 'E': r = 0xff; gg = 0; b = 0xff; break;
            case 'F': r = 0xff; gg = 0x80; b = 0; break;
            case 'H': r = 0x80; gg = 0x80; b = 0x80; break;
            case 'I': r = 0; gg = 0; b = 0xff; break;
            case 'J': r = 0; gg = 0xc0; b = 0; break;
            }
            if (r >= 0) { s++; color = rgb(r, gg, b); continue; }
            if (n == 0xA7) { s++; color = defcol; continue; }
            goto percent;
        }
        case 0x25:                      /* %RGB 色（数字 3 つ） */
        percent:
            if (*s == 0x20) { s--; goto backslash; }
            {
                int d0 = s[0] - '0', d1, d2;
                if (!s[0]) goto done;
                d1 = s[1] - '0'; if (!s[1]) goto done;
                d2 = s[2] - '0'; if (!s[2]) goto done;
                s += 3;
                color = rgb(d2 << 5, d1 << 5, d0 << 5);
            }
            continue;
        case 0x5C:                      /* \n は改行、\X は X を描く */
        backslash:
            c = *s++;
            if (c == 'n') goto newline;
            if (!c) goto done;
            break;
        }
        /* 普通の字 */
        if (f->icon[c]) {
            void **vt;
            ICON_SET(f->icon[c], 0, surf);
            vt = *(void ***)f->icon[c];
            ((IconDrawFn)vt[6])(f->icon[c], 0, x, y);
            ((IconDoneFn)vt[4])(f->icon[c], 0, 0);
            x += gw(f, c);
            continue;
        }
        g = f->glyph[c];
        if (!g) continue;
        if (x + g->w <= clip->right && y <= clip->bottom - f->lineh && y >= clip->top && x >= clip->left) {
            const uint8_t *d = g->data;
            int n = g->nbytes, xend = x + g->w - 1, cx = x, row = 0;
            while (n-- > 0) {
                int b = *d++, v = b & 15, run = ((b >> 4) & 15) + 1;
                while (run-- > 0) {
                    if (v) {
                        if (bpp == 2) {
                            uint16_t *p = (uint16_t *)base + rowpix + row + cx;
                            *p = color;
                            if (f->shadow) p[ppl + 1] = 0;
                        } else {
                            uint8_t *p = base + rowpix + row + cx;
                            *p = (uint8_t)v;
                            if (f->shadow) p[ppl + 1] = 0;
                        }
                    }
                    if (++cx > xend) { cx = x; row += ppl; }
                }
            }
        }
        x += g->w;
    }
done:
    ((UnlockFn)surf->vt[3])(surf, 0);
    return x;
}

/* Font::Width(str) → 幅（改行は数えない） */
static int __fastcall my_width(Font *f, void *edx, const uint8_t *s)
{
    int w = 0;
    GSet *gs;
    if (!s) return 0;
    gs = set_for(f);
    for (;;) {
        int c = *s++;
        if (!c) break;
        if (sjis_lead(c)) {
            if (sjis_trail(*s)) { w += gs ? (c == HALF_LEAD ? (gs->adv + 1) / 2 : gs->adv) : gw(f, c) + gw(f, *s); s++; continue; }
            if (!*s) break;
        }
        switch (c) {
        case 0xA7: {
            int n = *s;
            if (n == 0xA7 || (n >= 'A' && n <= 'J') || n == 'M' || n == 'N' || n == 'R' || n == 'W' || n == 'Y' || n == 'Z') s++;
            else { if (!s[0] || !s[1] || !s[2]) return w; s += 3; }
            continue;
        }
        case 0x25:
            if (!s[0] || !s[1] || !s[2]) return w;
            s += 3; continue;
        case 0x20: case 0xA0:
            w += gw(f, 0x20); continue;
        case 0x0A: case 0x0D:
            continue;
        case 0x5C:
            c = *s++;
            if (!c) return w;
            if (c == 'n') continue;
            break;
        }
        w += gw(f, c);
    }
    return w;
}

int font_width(Font *f, const uint8_t *s) { return my_width(f, 0, s); }

void font_init(void)
{
    glyphs_load();
    logf_("glyph sets %d", g_nset);
    hook_jmp(0x411e4d, my_draw);
    hook_jmp(0x4129c4, my_width);
}
