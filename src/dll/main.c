/* DHJP: Darkest Hour (Steam 1.05.2) の日本語表示 DLL。
   winmm.dll としてゲームのフォルダに置くと、Shift_JIS の訳ファイルを日本語で表示する。
   DLL を消せば元の表示に戻る（訳ファイルそのものは別に入れる）。 */
#include "dhjp.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>

void proxy_init(void);
static HMODULE g_self;

#ifdef DHJP_TEST
int g_test;
static FILE *g_log;
static CRITICAL_SECTION g_logcs;
void logf_(const char *fmt, ...)
{
    va_list a;
    if (!g_log) return;
    EnterCriticalSection(&g_logcs);
    va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
    LeaveCriticalSection(&g_logcs);
}
#endif

void patch_bytes(uint32_t at, const void *b, int n)
{
    DWORD o;
    VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &o);
    memcpy((void *)at, b, n);
    VirtualProtect((void *)at, n, o, &o);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, n);
}

void hook_jmp(uint32_t at, void *to)
{
    uint8_t j[5]; j[0] = 0xE9; *(int32_t *)(j + 1) = (int32_t)((uint32_t)to - at - 5);
    patch_bytes(at, j, 5);
}

/* at の先頭 n バイトを写して元へ戻る踏み台 */
void *make_tramp(uint32_t at, int n)
{
    uint8_t *t = VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(t, (void *)at, n);
    t[n] = 0xE9; *(int32_t *)(t + n + 1) = (int32_t)(at + n - ((uint32_t)t + n + 5));
    return t;
}

const void *res_get(int id, DWORD *size)
{
    HRSRC r = FindResourceA(g_self, MAKEINTRESOURCEA(id), "DHJP");
    HGLOBAL g;
    if (!r) { *size = 0; return 0; }
    g = LoadResource(g_self, r); *size = SizeofResource(g_self, r);
    return LockResource(g);
}

static void **iat_slot(HMODULE m, const char *dll, const char *fn)
{
    uint8_t *b = (uint8_t *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(b + dd->VirtualAddress);
    for (; d->Name; d++) {
        IMAGE_THUNK_DATA *o, *t;
        if (_stricmp((char *)(b + d->Name), dll)) continue;
        o = (IMAGE_THUNK_DATA *)(b + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        t = (IMAGE_THUNK_DATA *)(b + d->FirstThunk);
        for (; o->u1.AddressOfData; o++, t++) {
            if (o->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            if (!strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + o->u1.AddressOfData))->Name, fn)) return (void **)&t->u1.Function;
        }
    }
    return 0;
}
void *iat_hook(const char *dll, const char *fn, void *nf)
{
    void **s = iat_slot(GetModuleHandleA(0), dll, fn), *old;
    DWORD o;
    if (!s) { logf_("IAT %s!%s not found", dll, fn); return 0; }
    old = *s;
    VirtualProtect(s, 4, PAGE_READWRITE, &o); *s = nf; VirtualProtect(s, 4, o, &o);
    return old;
}

/* 呼び出し元が IAT を通らない API のための先頭書き換え */
void *api_hook(const char *dll, const char *fn, void *nf)
{
    uint8_t *p = (uint8_t *)GetProcAddress(GetModuleHandleA(dll), fn);
    static const uint8_t pro[] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    if (p && !memcmp(p, pro, 5)) {
        uint8_t *t = VirtualAlloc(0, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        memcpy(t, p, 5); t[5] = 0xE9; *(int32_t *)(t + 6) = (int32_t)((uint32_t)p + 5 - ((uint32_t)t + 10));
        hook_jmp((uint32_t)p, nf);
        return t;
    }
    if (p && p[0] == 0xFF && p[1] == 0x25) {
        void *orig = **(void ***)(p + 2);
        hook_jmp((uint32_t)p, nf);
        return orig;
    }
    return iat_hook(dll, fn, nf);
}

/* ---- 訳ファイルの振り向け ----
 * ゲームが読むファイルを、ゲームのフォルダに置いた訳のフォルダから読ませる（ゲームのファイルは書き換えない）。
 * 探す順: JPN1052_diff\Darkest Hour\… → JPN1051_classic_a02\Darkest Hour\… → ゲーム本来のファイル */
static const char *const k_trdirs[] = { "JPN1052_diff\\Darkest Hour\\", "JPN1051_classic_a02\\Darkest Hour\\" };
static char g_base[MAX_PATH];   /* ゲームのフォルダ（末尾に \） */
static int g_baselen;
static HANDLE (WINAPI *o_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

static int redirect(const char *p, char *out)
{
    char full[MAX_PATH], *rel, *fp;
    DWORD n, at;
    int i;
    if (!p || !*p) return 0;
    n = GetFullPathNameA(p, MAX_PATH, full, &fp);
    if (!n || n >= MAX_PATH) return 0;
    for (rel = full; *rel; rel++) if (*rel == '/') *rel = '\\';
    if ((int)n <= g_baselen || _strnicmp(full, g_base, g_baselen)) return 0;
    rel = full + g_baselen;
    if (!_strnicmp(rel, "JPN105", 6) || !_strnicmp(rel, "save games\\", 11)) return 0;
    for (i = 0; i < 2; i++) {
        size_t a = strlen(k_trdirs[i]);
        if (g_baselen + a + strlen(rel) >= MAX_PATH) continue;
        memcpy(out, g_base, g_baselen);
        memcpy(out + g_baselen, k_trdirs[i], a);
        strcpy(out + g_baselen + a, rel);
        at = GetFileAttributesA(out);
        if (at != INVALID_FILE_ATTRIBUTES && !(at & FILE_ATTRIBUTE_DIRECTORY)) return 1;
    }
    return 0;
}

static HANDLE WINAPI h_CreateFileA(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    char alt[MAX_PATH];
    if (c == OPEN_EXISTING && !(a & (GENERIC_WRITE | GENERIC_ALL)) && redirect(p, alt)) {
        logf_("redirect %s", alt + g_baselen);
        return o_CreateFileA(alt, a, s, sa, c, f, t);
    }
    return o_CreateFileA(p, a, s, sa, c, f, t);
}

static void redirect_init(void)
{
    char *e;
    DWORD n = GetModuleFileNameA(0, g_base, MAX_PATH);
    if (!n || n >= MAX_PATH || !(e = strrchr(g_base, '\\'))) return;
    e[1] = 0;
    for (e = g_base; *e; e++) if (*e == '/') *e = '\\';
    g_baselen = (int)strlen(g_base);
    o_CreateFileA = iat_hook("KERNEL32.dll", "CreateFileA", h_CreateFileA);
}

/* 対応する exe か（Steam 版 1.05.2）: フォント関数の先頭と版の文字列で確かめる */
static int game_ok(void)
{
    static const uint8_t draw[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x78, 0x89, 0x4D, 0x94 };
    static const uint8_t width[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20, 0x89, 0x4D, 0xE8 };
    __try {
        static const uint8_t label[] = { 0x6A, 0xFF, 0x68, 0xC0, 0xA6, 0x7B, 0x00 };
        static const uint8_t settext[] = { 0x81, 0xEC, 0x04, 0x09, 0x00, 0x00, 0x66, 0x8B, 0x84, 0x24, 0x0C, 0x09 };
        static const uint8_t upper[] = { 0x8B, 0x54, 0x24, 0x04, 0x53, 0x56, 0x57 };
        return !memcmp((void *)0x411e4d, draw, sizeof draw) && !memcmp((void *)0x4129c4, width, sizeof width) &&
               !memcmp((void *)0x433f90, label, sizeof label) && !memcmp((void *)0x4361c0, settext, sizeof settext) &&
               !memcmp((void *)0x4367a0, settext, sizeof settext) && !memcmp((void *)0x429c80, upper, sizeof upper) &&
               !memcmp((void *)0x607b00, "\x33\xc0\x8b\xb4\x24\x38\x02\x00", 8) &&
               !memcmp((void *)0x6d9dc3, "\x33\xc0\x8b\xb4\x24\x34\x09\x00", 8) &&
               !memcmp((void *)0x6da964, "\x33\xc0\x8b\x8c\x24\x30\x09\x00", 8);
    } __except (1) { return 0; }
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID p)
{
    if (r != DLL_PROCESS_ATTACH) return TRUE;
    g_self = h;
    DisableThreadLibraryCalls(h);
    proxy_init();
#ifdef DHJP_TEST
    {
        char v[260];
        if (GetEnvironmentVariableA("DHJP_TEST", v, sizeof v)) g_test = atoi(v) ? atoi(v) : 1;
        if (GetEnvironmentVariableA("DHJP_LOG", v, sizeof v)) {
            InitializeCriticalSection(&g_logcs);
            g_log = fopen(v, "w");
        }
    }
#endif
    if (!game_ok()) { logf_("unsupported exe"); return TRUE; }
#ifdef DHJP_TEST
    if (!GetEnvironmentVariableA("DHJP_NOFONT", 0, 0))
#endif
    font_init();
    text_init();
    redirect_init();
#ifdef DHJP_TEST
    if (g_test) test_init();
#endif
    logf_("DHJP ready");
    return TRUE;
}
