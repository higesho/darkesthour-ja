/* 日本語で長くなった文字列への手当て（ゲームの固定長の入れ物と、1 バイトずつの切り詰め） */
#include "dhjp.h"
#include <string.h>

/* 文字の境目で n バイト以内に収める */
static int cut_len(const uint8_t *s, int n)
{
    int i = 0;
    while (s[i] && i < n) {
        int k = (sjis_lead(s[i]) && sjis_trail(s[i + 1])) ? 2 : 1;
        if (i + k > n) break;
        i += k;
    }
    return i;
}

/* 文字ラベル（0x433f90, thiscall: font, str, 幅, 色, a5, a6）
   this+0x138 に str を 256 バイトの枠へそのまま写し、this+0x34 に幅で切り詰めた表示用を作る。
   日本語は 2 バイトなので枠を越えることがある → 255 バイトで切ってから渡し、切り詰めも字単位でやり直す */
typedef void *(__fastcall *LabelFn)(void *t, void *edx, Font *f, const uint8_t *s, int maxw, uint32_t col, uint32_t a5, uint32_t a6);
static LabelFn o_label;
static void *__fastcall h_label(void *t, void *edx, Font *f, const uint8_t *s, int maxw, uint32_t col, uint32_t a5, uint32_t a6)
{
    uint8_t buf[256];
    void *r;
    if (s && strlen((const char *)s) > 255) {
        int n = cut_len(s, 255);
        memcpy(buf, s, n); buf[n] = 0; s = buf;
    }
    r = o_label(t, edx, f, s, maxw, col, a5, a6);
    if (s && f && font_width(f, s) > maxw) {
        uint8_t *out = (uint8_t *)t + 0x34;
        int dot = f->glyph['.'] ? f->glyph['.']->w : f->defw, avail = maxw - dot * 3, i = 0;
        char one[3];
        while (s[i] && avail > 0 && i < 0x100 - 5) {
            int k = (sjis_lead(s[i]) && sjis_trail(s[i + 1])) ? 2 : 1;
            memcpy(one, s + i, k); one[k] = 0;
            avail -= font_width(f, (const uint8_t *)one);
            memcpy(out + i, s + i, k); i += k;
        }
        memcpy(out + i, "...", 4);
    }
    return r;
}

/* 文字枠の折り返し（0x4361c0 と 0x4367a0, thiscall: str, 色; ret 8。違いは行を足す関数だけ）
   元は空白でしか折り返さず、単語の入れ物も 256 バイト → 日本語は 1 字ずつ折り返せるようにする。
   行頭禁則（、。」 など）は前の字にくっつけ、行末禁則（「 など）は次の字にくっつける */
typedef void (__fastcall *AddFn)(void *t, void *edx, char *line);

static int in_list(const uint8_t *p, const uint16_t *l)
{
    int c = (p[0] << 8) | p[1], i;
    for (i = 0; l[i]; i++) if (l[i] == c) return 1;
    return 0;
}
/* 行頭に来てはいけない字（Shift_JIS、外字 0xF0xx は半角カナ）: 、。，．・：；？！ー－…‥」』）】〕］｝〉》”’ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ々ゝゞヽヾ％ */
static const uint16_t k_close[] = { 0x8141, 0x8142, 0x8143, 0x8144, 0x8145, 0x8146, 0x8147, 0x8148, 0x8149, 0x815B, 0x817C, 0x8163, 0x8164, 0x8176, 0x8178, 0x816A, 0x817A, 0x816C, 0x816E, 0x8170, 0x8172, 0x8174, 0x8168, 0x8166, 0x829F, 0x82A1, 0x82A3, 0x82A5, 0x82A7, 0x82C1, 0x82E1, 0x82E3, 0x82E5, 0x82EC, 0x8340, 0x8342, 0x8344, 0x8346, 0x8348, 0x8362, 0x8383, 0x8385, 0x8387, 0x838E, 0x8395, 0x8396, 0x8158, 0x8154, 0x8155, 0x8152, 0x8153, 0x8193, 0xF040, 0xF042, 0xF043, 0xF044, 0xF047, 0xF048, 0xF049, 0xF04A, 0xF04B, 0xF04C, 0xF04D, 0xF04E, 0xF04F, 0xF07D, 0xF07E, 0 };
/* 行末に来てはいけない字: 「『（【〔［｛〈《“‘ */
static const uint16_t k_open[] = { 0x8175, 0x8177, 0x8169, 0x8179, 0x816B, 0x816D, 0x816F, 0x8171, 0x8173, 0x8167, 0x8165, 0xF041, 0 };
static int is_close(const uint8_t *p)
{
    if (p[0] < 0x80) return p[0] && strchr(",.!?:;)]}%'\"", p[0]) != 0;
    return sjis_lead(p[0]) && sjis_trail(p[1]) && in_list(p, k_close);
}
static int is_open(const uint8_t *p)
{
    if (p[0] < 0x80) return p[0] && strchr("([{", p[0]) != 0;
    return sjis_lead(p[0]) && sjis_trail(p[1]) && in_list(p, k_open);
}
static int is_jp(const uint8_t *p) { return sjis_lead(p[0]) && sjis_trail(p[1]); }
static int ch_len(const uint8_t *p) { return is_jp(p) ? 2 : 1; }
static int word_byte(int c) { return c > 0x20 && !sjis_lead(c); }  /* 英数の単語になるバイト */

/* s から 1 つの折り返し単位を取り出してその長さを返す（空白・改行・終わりなら 0） */
static int next_token(const uint8_t *s)
{
    int n = 0;
    while (is_open(s + n)) n += ch_len(s + n);           /* 開き括弧は次の字と一緒に */
    if (is_jp(s + n)) n += 2;
    else if (word_byte(s[n])) while (word_byte(s[n])) n++;
    else return n;                                         /* 開き括弧だけ、または 0 */
    while (is_close(s + n)) n += ch_len(s + n);           /* 閉じ括弧・句読点は前の字と一緒に */
    if (s[n] == ' ') n++;                                  /* 元と同じく単語の後の空白 1 つを含める */
    return n;
}

/* 折り返しの本体。add は行を 1 つ足す。indent があれば、幅で折り返した次の行の頭に字下げを入れる */
typedef void (*EmitFn)(void *t, char *line);
typedef void (__fastcall *IndentFn)(void *t, void *edx, const char *ind, char *line);
static void wrap_core(void *t, const uint8_t *s, Font *f, int boxw, EmitFn add, IndentFn indent)
{
    char line[0x800], tok[0x200];
    int len = 0, base = 0, lw = 0;   /* base: 字下げの長さ（字下げだけの行は空とみなす）、lw: 行の幅 */
    line[0] = 0;
    for (;;) {
        int c = *s, n, tw;
        if (!c) { if (len > base) add(t, line); break; }
        if (c == '\n' || c == '\r') { add(t, line); line[0] = 0; len = base = lw = 0; s++; continue; }
        n = next_token(s);
        if (n <= 0) n = 1;                                 /* 空白や制御文字は 1 バイトずつ */
        if (n > (int)sizeof tok - 1) n = cut_len(s, sizeof tok - 1);
        memcpy(tok, s, n); tok[n] = 0; s += n;
        tw = font_width(f, (uint8_t *)tok);                /* 行の幅は足していく（毎回測り直すと長い文で重い） */
        if ((len > base && tw + lw >= boxw) || len + n >= 0x100 - 1) {   /* 行はゲーム側で 256 バイトの枠に入ることがある */
            add(t, line); line[0] = 0; len = base = lw = 0;
            if (indent) { indent(t, 0, (const char *)0x86d2c4, line); len = base = (int)strlen(line); lw = font_width(f, (uint8_t *)line); }
        }
        memcpy(line + len, tok, n + 1); len += n; lw += tw;
    }
}

/* 文字枠（0x4361c0 と 0x4367a0, thiscall: str, 色; ret 8。違いは行を足す関数だけ） */
static void emit1(void *t, char *line) { ((AddFn)0x4364b0)(t, 0, line); }
static void emit2(void *t, char *line) { ((AddFn)0x436660)(t, 0, line); }
static void settext(uint8_t *t, const uint8_t *s, uint32_t col, EmitFn add)
{
    *(uint16_t *)(t + 0x5a) = (uint16_t)col;
    wrap_core(t, s, *(Font **)(t + 0x56), *(int *)(t + 0x2e), add, 0);
    *(uint32_t *)(t + 0x3e) = *(uint32_t *)(t + 4);
    *(uint32_t *)(t + 0x26) = 0;
}
static void __fastcall h_settext1(uint8_t *t, void *edx, const uint8_t *s, uint32_t col) { settext(t, s, col, emit1); }
static void __fastcall h_settext2(uint8_t *t, void *edx, const uint8_t *s, uint32_t col) { settext(t, s, col, emit2); }

/* 行の一覧を持つ文章の部品（0x607a30 / 0x6d9cc0 / 0x6da890 の作成関数の中の折り返し）。
   元はどれも空白でしか折り返さず、単語の入れ物は 256 バイト（日本語の長い文であふれる）。
   折り返しの部分だけをこちらに置き換える: 行はゲームの new で写して 0x427b00 で一覧に足す */
typedef void *(__cdecl *NewFn)(size_t);
typedef void (__fastcall *ListAddFn)(void *t, void *edx, char *s);
static void emit_list(void *t, char *line)
{
    size_t n = strlen(line) + 1;
    char *d = ((NewFn)0x7a635c)(n);
    memcpy(d, line, n);
    ((ListAddFn)0x427b00)(t, 0, d);
}
static void __cdecl wrap607(uint8_t *t, const uint8_t *s) { wrap_core(t, s, *(Font **)(t + 0x40), 0x146, emit_list, 0); }
static void __cdecl wrap6d9(uint8_t *t, const uint8_t *s) { wrap_core(t, s, *(Font **)(t + 0x4c), *(int *)(t + 0x44), emit_list, (IndentFn)0x6da1e0); }
static void __cdecl wrap6da(uint8_t *t, const uint8_t *s) { wrap_core(t, s, *(Font **)(t + 0x4c), *(int *)(t + 0x44), emit_list, (IndentFn)0x6dad80); }
static const uint32_t r607 = 0x607d8d, r6d9 = 0x6da180, r6da = 0x6dad2a;
/* 各関数のループの頭（xor eax,eax）から入り、ループの後へ戻る。ebp = this、文字列は引数の位置から */
__declspec(naked) static void stub607(void)
{ __asm { push dword ptr [esp + 0x238]
          push ebp
          call wrap607
          add esp, 8
          xor ebx, ebx
          jmp dword ptr [r607] } }
__declspec(naked) static void stub6d9(void)
{ __asm { push dword ptr [esp + 0x934]
          push ebp
          call wrap6d9
          add esp, 8
          xor ebx, ebx
          jmp dword ptr [r6d9] } }
__declspec(naked) static void stub6da(void)
{ __asm { push dword ptr [esp + 0x930]
          push ebp
          call wrap6da
          add esp, 8
          jmp dword ptr [r6da] } }

/* 大文字にする（0x429c80, cdecl: src, dst）: 元は CharUpperBuffA で、日本語の 2 バイト目まで変えてしまう。
   日本語を含むときは ASCII の a-z だけを大文字にする（英語だけの文字列は元の関数のまま） */
typedef void (__cdecl *UpperFn)(const uint8_t *src, uint8_t *dst);
static UpperFn o_upper;
static void __cdecl h_upper(const uint8_t *src, uint8_t *dst)
{
    int i, jp = 0;
    for (i = 0; src[i]; i++) if (is_jp(src + i)) { jp = 1; break; }
    if (!jp) { o_upper(src, dst); return; }
    for (i = 0; src[i]; ) {
        if (is_jp(src + i)) { dst[i] = src[i]; dst[i + 1] = src[i + 1]; i += 2; continue; }
        dst[i] = (src[i] >= 'a' && src[i] <= 'z') ? src[i] - 0x20 : src[i];
        i++;
    }
    dst[i] = 0;
}

void text_init(void)
{
    o_label = (LabelFn)make_tramp(0x433f90, 7);
    hook_jmp(0x433f90, h_label);
    hook_jmp(0x4361c0, h_settext1);
    hook_jmp(0x4367a0, h_settext2);
    hook_jmp(0x607b00, stub607);
    hook_jmp(0x6d9dc3, stub6d9);
    hook_jmp(0x6da964, stub6da);
    o_upper = (UpperFn)make_tramp(0x429c80, 7);
    hook_jmp(0x429c80, h_upper);
}
