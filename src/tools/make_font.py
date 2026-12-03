# build/glyphs.bin を作る: Shift_JIS(cp932) の全角の字すべて + 半角カナ（外字）の字形を、行の高さ別の組で
#   'DHJF' u32 nsets; 各組: u16 cw, u16 ch, u16 adv, i16 yoff, u32 n, u16 code[n] (+詰め), 4bit 濃さ [n][ch][(cw+1)/2]
import os, sys, struct, glob
from PIL import Image, ImageDraw, ImageFont
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.dirname(ROOT)
FONT = os.path.join(ROOT, 'font')

# 組: (種類, ファイル, 字の幅=送り, 高さ, 縦のずらし, 大きさ)
SETS = [
    ('bdf', 'misaki_gothic_2nd.bdf', 8, 8, 0, 0),
    ('bdf', 'shnmk12.bdf', 12, 12, 0, 0),
    ('ttf', 'BIZUDGothic-Regular.ttf', 16, 16, 0, 16),
    ('ttf', 'BIZUDGothic-Bold.ttf', 18, 18, 0, 18),
    ('ttf', 'BIZUDGothic-Bold.ttf', 22, 22, 0, 22),
]

def charset():
    cs = set()
    src = [os.path.join(GAME, 'JPN1051_classic_a02', 'Darkest Hour'), os.path.join(ROOT, 'diff')]
    for d in src:
        for root, _, files in os.walk(d):
            for f in files:
                if not f.lower().endswith(('.csv', '.txt', '.inc', '.eug')): continue
                b = open(os.path.join(root, f), 'rb').read()
                i = 0
                while i < len(b) - 1:
                    c = b[i]
                    if (0x81 <= c <= 0x9f or 0xe0 <= c <= 0xfc) and 0x40 <= b[i + 1] <= 0xfc and b[i + 1] != 0x7f:
                        cs.add((c << 8) | b[i + 1]); i += 2
                    else: i += 1
    # 利用者が訳文を書き換えても出るように、Shift_JIS(cp932) の全角の字を全部入れる
    for lead in list(range(0x81, 0xa0)) + list(range(0xe0, 0xf0)) + list(range(0xfa, 0xfd)):
        for t in range(0x40, 0xfd):
            if t == 0x7f: continue
            code = (lead << 8) | t
            try: bytes([lead, t]).decode('cp932')
            except UnicodeDecodeError: continue
            cs.add(code)
    ok = []
    # 半角カナ（差分ファイルで外字 0xF040 + (b - 0xA1) に置き換えたもの）
    for b in range(0xa1, 0xe0):
        ok.append((0xf000 | (b - 0xa1 + 0x40), bytes([b]).decode('cp932')))
    for code in sorted(cs):
        if 0xf0 <= code >> 8 <= 0xf9: continue   # 外字（半角カナの置き換え）は上で入れた
        try: ch = bytes([code >> 8, code & 255]).decode('cp932')
        except UnicodeDecodeError: continue
        if len(ch) == 1: ok.append((code, ch))
    return sorted(ok)

def load_bdf(path):
    g = {}; jis = False
    lines = open(path, encoding='latin-1').read().split('\n')
    i = 0
    while i < len(lines):
        l = lines[i]
        if l.startswith('CHARSET_REGISTRY') and 'JISX0208' in l: jis = True
        if l.startswith('ENCODING'):
            enc = int(l.split()[1]); bbx = None; rows = []
            while not lines[i].startswith('BITMAP'):
                if lines[i].startswith('BBX'): bbx = list(map(int, lines[i].split()[1:]))
                i += 1
            i += 1
            while not lines[i].startswith('ENDCHAR'): rows.append(int(lines[i], 16)); i += 1
            if jis:
                hi, lo = enc >> 8, enc & 255
                try: ch = bytes([hi | 0x80, lo | 0x80]).decode('euc_jp')
                except Exception: ch = None
            else: ch = chr(enc)
            if ch: g[ch] = (bbx, rows)
        i += 1
    return g

def bdf_img(g, ch, cw, chh, ascent):
    if ch not in g: return None
    (w, h, ox, oy), rows = g[ch]
    nb = (w + 7) // 8
    im = Image.new('L', (cw, chh), 0)
    top = ascent - (h + oy)
    for r, v in enumerate(rows):
        for c in range(w):
            if v >> (nb * 8 - 1 - c) & 1:
                x, y = ox + c, top + r
                if 0 <= x < cw and 0 <= y < chh: im.putpixel((x, y), 255)
    return im

def main():
    cs = charset()
    print('chars', len(cs))
    out = [b'DHJF', struct.pack('<I', len(SETS))]
    for kind, fn, cw, chh, yoff, size in SETS:
        codes = []; bits = []
        if kind == 'bdf':
            g = load_bdf(os.path.join(FONT, fn))
            asc = chh - (2 if chh >= 12 else 1)
            for a in open(os.path.join(FONT, fn), encoding='latin-1'):
                if a.startswith('FONT_ASCENT'): asc = int(a.split()[1])
        else:
            ft = ImageFont.truetype(os.path.join(FONT, fn), size)
        for code, ch in cs:
            if code >> 8 == 0xf0:   # 半角カナ: 左半分に描く（BDF の組も TTF から）
                hf = ImageFont.truetype(os.path.join(FONT, fn if kind == 'ttf' else 'BIZUDGothic-Regular.ttf'), size or chh)
                im = Image.new('L', (cw, chh), 0)
                a_, d_ = hf.getmetrics()
                ImageDraw.Draw(im).text((0, (chh - (a_ + d_)) // 2), ch, font=hf, fill=255)
            elif kind == 'bdf':
                im = bdf_img(g, ch, cw, chh, asc)
                if im is None:   # BDF に無い字（NEC・IBM の拡張など）は TTF で同じ大きさに描く
                    hf = ImageFont.truetype(os.path.join(FONT, 'BIZUDGothic-Regular.ttf'), chh)
                    im = Image.new('L', (cw, chh), 0)
                    a_, d_ = hf.getmetrics()
                    ImageDraw.Draw(im).text((0, (chh - (a_ + d_)) // 2), ch, font=hf, fill=255)
            else:
                im = Image.new('L', (cw, chh), 0)
                d = ImageDraw.Draw(im)
                asc_, desc_ = ft.getmetrics()
                d.text((0, (chh - (asc_ + desc_)) // 2), ch, font=ft, fill=255)
            px = im.load()
            row = bytearray()
            for y in range(chh):
                for x in range(0, cw, 2):
                    a = px[x, y] * 15 // 255
                    b = px[x + 1, y] * 15 // 255 if x + 1 < cw else 0
                    if kind == 'ttf':   # 薄い画素は落とす（にじみ過ぎないように）
                        a = 0 if a < 3 else a; b = 0 if b < 3 else b
                    row.append(a << 4 | b)
            codes.append(code); bits.append(bytes(row))
        out.append(struct.pack('<HHHhI', cw, chh, cw, yoff, len(codes)))
        out.append(struct.pack('<%dH' % len(codes), *codes))
        if len(codes) & 1: out.append(b'\0\0')
        out.append(b''.join(bits))
        print(fn, cw, chh, len(codes))
    os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
    data = b''.join(out)
    open(os.path.join(ROOT, 'build', 'glyphs.bin'), 'wb').write(data)
    print('glyphs.bin', len(data))

if __name__ == '__main__':
    main()
