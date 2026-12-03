#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>

/* Darkest Hour 1.05.2 (Steam) のフォント */
typedef struct {
    uint8_t *data;      /* +0 RLE（下位 4 ビット = 色番号, 上位 4 ビット + 1 = 長さ） */
    int16_t nbytes;     /* +4 RLE のバイト数 */
    int16_t w;          /* +6 送り幅 */
} Glyph;
typedef struct {
    void *vt;           /* +0 */
    int defw;           /* +4 字形がないときの送り幅（= 画像の幅） */
    Glyph **glyph;      /* +8 [256] */
    char *name;         /* +0xc */
    int lineh;          /* +0x10 行の高さ */
    void *icon[256];    /* +0x14 字の代わりに描く絵 */
    uint8_t shadow;     /* +0x414 影付き */
} Font;

/* main.c */
#ifdef DHJP_TEST
extern int g_test;
void logf_(const char *fmt, ...);
#else
#define g_test 0
#define logf_(...) ((void)0)
#endif
void hook_jmp(uint32_t at, void *to);
void patch_bytes(uint32_t at, const void *b, int n);
const void *res_get(int id, DWORD *size);
void *iat_hook(const char *dll, const char *fn, void *nf);
void *api_hook(const char *dll, const char *fn, void *nf);

void *make_tramp(uint32_t at, int n);

/* text.c */
void text_init(void);

/* font.c */
int font_width(Font *f, const uint8_t *s);
void font_init(void);
int sjis_lead(int c);
int sjis_trail(int c);

#ifdef DHJP_TEST
void test_init(void);
void fakedd_init(void);
int fakedd_shot(const char *path);
#endif
