# 有志訳 JPN1051_classic_a02（DH 1.05.1 用）を Steam 版 1.05.2 に合わせる差分ファイルを作る。
#   出力: _jp/diff/Darkest Hour/...（訳ファイルの上に重ねて入れるファイルだけ）と work/diff_report.txt
# 1. 訳にあるファイル: 1.05.2 のファイルを土台に、訳の文（日本語の入った欄・行）を差し込む。
#    1.05.2 で増えた行・変わったデータは 1.05.2 のまま。結果が訳の原本と同じなら差分にしない。
# 2. 訳にないファイル: 英語の中の Shift_JIS の先行バイトと重なる字（é ö ü など）を ASCII にしたものを差分にする。
#    （DLL が 2 バイト文字と読んでしまうため。旧訳も Latin2Ascii で同じことをしている）
import os, re, sys, difflib, unicodedata, collections
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.dirname(ROOT)
JP = os.path.join(GAME, 'JPN1051_classic_a02', 'Darkest Hour')
OUT = os.path.join(ROOT, 'diff', 'Darkest Hour')
EXTS = ('.csv', '.txt', '.inc', '.eug')
SKIP_DIRS = {'_jp', 'JPN1051_classic_a02', 'Modding documentation', 'gfx', 'music', 'sfx', 'avi', 'save games'}
SKIP_FILES = {'settings.cfg', 'savedebug.txt', 'history.txt', 'invasions.txt',
              'distances.csv', 'adj-defs.csv', 'policy_effects.csv', 'event commands.txt'}   # 画面に出ない

def lead(c): return 0x81 <= c <= 0x9f or 0xe0 <= c <= 0xfc

SPECIAL = {'ß': 'ss', 'æ': 'ae', 'Æ': 'AE', 'ø': 'o', 'Ø': 'O', 'œ': 'oe', 'Œ': 'OE', 'ð': 'd', 'Ð': 'D', 'þ': 'th', 'Þ': 'Th',
           '‘': "'", '’': "'", '‚': ',', '“': '"', '”': '"', '„': '"', '…': '...',
           '–': '-', '—': '-', '•': '*', '€': 'EUR', '™': 'TM', 'ˆ': '^', '‹': '<',
           '›': '>', '˜': '~', '†': '+', '‡': '+', '‰': '%', 'ƒ': 'f', '÷': '/', '×': 'x'}

def asc_byte(b):
    ch = bytes([b]).decode('cp1252', errors='replace')
    if ch in SPECIAL: return SPECIAL[ch].encode()
    d = ''.join(c for c in unicodedata.normalize('NFKD', ch) if not unicodedata.combining(c))
    d = d.encode('ascii', errors='ignore')
    return d if d else b'?'

def asciify(b):
    """英語（cp1252）の中で Shift_JIS の先行バイトになる字だけを置き換える"""
    if not any(lead(c) for c in b): return b
    out = bytearray()
    for c in b:
        if lead(c): out += asc_byte(c)
        else: out.append(c)
    return bytes(out)

def asciify_code(line):
    """文書の行: # より後（コメント）はそのまま、前だけ置き換える。CSV の # 行もそのまま"""
    q = False
    for i, c in enumerate(line):
        if c == 0x22: q = not q
        elif c == 0x23 and not q: return asciify(line[:i]) + line[i:]
    return asciify(line)

def has_jp(b):
    i = 0
    while i < len(b) - 1:
        if lead(b[i]) and 0x40 <= b[i + 1] <= 0xfc and b[i + 1] != 0x7f: return True
        i += 1
    return False

def split_lines(b):
    return b.split(b'\n')   # 改行は \r\n のまま保つ（\r は各行の末尾に残る）

# 訳の中の半角カナ（0xA1-0xDF）は、ゲームのフォントでは西欧の字（À ± など）として描かれてしまう。
# 日本語を含む欄（と訳で英語から変わった欄）だけ外字の半角カナにする（0xA7 は色の指定 § なのでそのまま）
def zen_field(b, force=False):
    if not force and not has_jp(b): return b
    out = bytearray(); i = 0; run = bytearray()
    def flush():
        # 半角カナは外字 0xF040 + (b - 0xA1) にする（DLL が半分の幅で描く）。全角にすると幅が倍になって枠からはみ出す
        for c in run: out.extend(bytes([0xf0, c - 0xa1 + 0x40]))
        run.clear()
    while i < len(b):
        c = b[i]
        if lead(c) and i + 1 < len(b): flush(); out += b[i:i + 2]; i += 2; continue
        if 0xa1 <= c <= 0xdf and c != 0xa7: run.append(c); i += 1; continue
        flush(); out.append(c); i += 1
    flush()
    return bytes(out)

def zen(data, csv):
    lines = split_lines(data)
    if csv: return b'\n'.join(b';'.join(zen_field(f) for f in l.split(b';')) for l in lines)
    return b'\n'.join(zen_field(l) for l in lines)

# ---------- CSV ----------
def csv_key(fields, config):
    if config: return fields[0].strip()
    for f in fields:
        s = f.strip()
        if s.isdigit(): return s
    return fields[0].strip()

def merge_csv(en, jp, config):
    el = split_lines(en); jl = split_lines(jp)
    jmap = {}; cnt = collections.Counter()
    for l in jl:
        f = l.rstrip(b'\r').split(b';')
        if len(f) < 2: continue
        k = csv_key([x.decode('latin-1') for x in f], config)
        cnt[k] += 1; jmap[(k, cnt[k])] = f
    out = []; cnt2 = collections.Counter(); used = 0; added = 0
    for l in el:
        cr = l.endswith(b'\r'); body = l.rstrip(b'\r')
        f = body.split(b';')
        if len(f) < 2 or body.lstrip().startswith(b'#'): out.append(asciify_code(l)); continue
        k = csv_key([x.decode('latin-1') for x in f], config)
        cnt2[k] += 1
        j = jmap.get((k, cnt2[k]))
        nf = []
        for i, x in enumerate(f):
            if j is not None and i < len(j) and j[i] != x and has_jp(j[i]): nf.append(j[i]); used += 1
            elif j is not None and i < len(j) and j[i].strip() == asciify(x).strip(): nf.append(j[i])
            elif config and i != 1: nf.append(x)      # 英語以外の言語の列は画面に出ないので触らない
            else: nf.append(asciify(x))
        if j is None: added += 1
        out.append(b';'.join(nf) + (b'\r' if cr else b''))
    return b'\n'.join(out), used, added

# config の文字列表: ゲームは config の全 CSV を読み、キーはどのファイルにあってもよい。
# 訳はキーを別のファイルへ移したり、元のファイルを空（#EOF だけ）にしたりしているので、
# 訳の config 全体からキー → 訳文の表を作り、1.05.2 の各ファイルの各行へ差し込む。
# 訳文は日本語でなくても（数字の月など）使う。ただし % の書式が 1.05.2 の英語と違う行は英語のまま。
FMT = re.compile(rb'%[-+ #0]*\d*(?:\.\d+)?[a-zA-Z%]')
_jpdict = {}
def fmts(b): return [x for x in FMT.findall(b) if x != b'%%']
def norm_en(b): return re.sub(rb'\s+', b' ', asciify(b)).strip().lower()
def jp_dict(d):
    """訳の config フォルダ d のキー → (訳文, 訳を作ったときの英語)"""
    if d in _jpdict: return _jpdict[d]
    m = {}
    if os.path.isdir(d):
        for f in sorted(os.listdir(d)):
            if not f.lower().endswith('.csv'): continue
            for l in split_lines(open(os.path.join(d, f), 'rb').read()):
                fl = l.rstrip(b'\r').split(b';')
                if len(fl) < 2 or l.lstrip().startswith(b'#'): continue
                k = fl[0].strip().upper()
                if k and k not in m: m[k] = (fl[1], fl[2] if len(fl) > 2 else b'')
    _jpdict[d] = m
    return m

cfg_stats = collections.Counter()
untrans = []
def merge_launcher(en, jp):
    # ランチャーの表は 1.05.2 も訳も UTF-8。訳のある行の英語の欄だけを訳に替え、ほかはそのまま
    jm = {}
    for l in split_lines(jp):
        f = l.rstrip(b'\r').split(b';')
        if len(f) > 1 and not l.startswith(b'#'): jm.setdefault(f[0].strip().upper(), f[1])
    out = []
    for l in split_lines(en):
        cr = l.endswith(b'\r'); f = l.rstrip(b'\r').split(b';')
        if len(f) > 1 and not l.startswith(b'#') and f[0].strip().upper() in jm: f[1] = jm[f[0].strip().upper()]
        out.append(b';'.join(f) + (b'\r' if cr else b''))
    return b'\n'.join(out)

def merge_config(rel, en):
    parts = rel.split(os.sep)
    dicts = []
    if len(parts) > 2 and parts[0].lower() == 'mods':
        dicts.append(jp_dict(os.path.join(JP, parts[0], parts[1], 'config')))
    dicts.append(jp_dict(os.path.join(JP, 'config')))
    dicts.append(jp_dict(os.path.join(JP, 'Mods', 'Darkest Hour Full', 'config')))
    out = []
    for l in split_lines(en):
        cr = l.endswith(b'\r'); body = l.rstrip(b'\r')
        f = body.split(b';')
        if len(f) < 2 or body.lstrip().startswith(b'#'): out.append(asciify_code(l)); continue
        k = f[0].strip().upper()
        hit = None
        for d in dicts:
            if k in d: hit = d[k]; break
        same_en = hit is not None and norm_en(hit[1]) == norm_en(f[1])
        if hit is not None and (same_en or fmts(hit[0]) == fmts(f[1])):
            f[1] = zen_field(hit[0], hit[0].strip() != f[1].strip()); cfg_stats['jp' if same_en else 'jp-changed-en'] += 1
        else:
            cfg_stats['fmt' if hit is not None else 'none'] += 1
            if re.search(rb'[A-Za-z]{2}', f[1]): untrans.append((rel, f[0], f[1]))
            f[1] = asciify(f[1])
        out.append(b';'.join(f) + (b'\r' if cr else b''))
    return b'\n'.join(out)

# 名前の一覧（部隊名の候補）: 国ごとの候補の並び。訳の候補を使い、訳にない国（と種類）の候補だけ英語を足す
KEEP_JP = ('famous_quotes.csv',)   # 引用文そのものがキーで、訳は両方の列を訳している → 訳のまま
POOLS = ('airnames.csv', 'armynames.csv', 'navynames.csv', 'unitnames.csv')
def merge_pool(en, jp):
    def gkey(l):
        f = l.rstrip(b'\r').split(b';')
        if len(f) < 2 or l.startswith(b'#'): return None
        return b';'.join(f[:-1]).strip().upper()
    jk = set(k for k in (gkey(l) for l in split_lines(jp)) if k)
    add = [asciify(l.rstrip(b'\r')) for l in split_lines(en) if gkey(l) and gkey(l) not in jk]
    if not add: return jp, 0
    body = jp.rstrip(b'\r\n')
    return body + b'\r\n' + b''.join(a + b'\r\n' for a in add), len(add)

# ---------- txt / inc / eug（Paradox の文書） ----------
QUOTE = re.compile(rb'"[^"\n]*"')
def skel(l):
    s = l.split(b'#')[0] if b'"' not in l.split(b'#')[0] or True else l
    s = QUOTE.sub(b'""', l)
    s = s.split(b'#')[0]
    s = re.sub(rb'[\x80-\xff]+', b'', s)
    return re.sub(rb'\s+', b' ', s).strip().lower()

def merge_txt(en, jp):
    el = split_lines(en); jl = split_lines(jp)
    es = [skel(l) for l in el]; js = [skel(l) for l in jl]
    sm = difflib.SequenceMatcher(None, es, js, autojunk=False)
    out = [None] * len(el); used = 0
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == 'equal':
            for k in range(i2 - i1):
                e, j = el[i1 + k], jl[j1 + k]
                out[i1 + k] = j
                if has_jp(j): used += 1
        elif tag == 'replace' and i2 - i1 == j2 - j1:
            # 1 行ずつ対応するときは、引用符の外が同じ行だけ訳を使う
            for k in range(i2 - i1):
                e, j = el[i1 + k], jl[j1 + k]
                out[i1 + k] = asciify_code(e)
    for i in range(len(el)):
        if out[i] is None: out[i] = asciify_code(el[i])
    return b'\n'.join(out), used

def is_config(rel):
    r = rel.lower()
    return r.endswith('.csv') and (r.startswith('config' + os.sep) or (os.sep + 'config' + os.sep) in r)

def game_files():
    for root, dirs, files in os.walk(GAME):
        rel = os.path.relpath(root, GAME)
        top = rel.split(os.sep)[0]
        if top in SKIP_DIRS or rel.startswith('_jp'): dirs[:] = []; continue
        for f in files:
            if f.lower().endswith(EXTS) and f not in SKIP_FILES:
                yield os.path.normpath(os.path.join(rel, f))

def main():
    import shutil
    if os.path.isdir(os.path.join(ROOT, 'diff')): shutil.rmtree(os.path.join(ROOT, 'diff'))
    jpfiles = {}
    for root, _, files in os.walk(JP):
        for f in files:
            p = os.path.normpath(os.path.relpath(os.path.join(root, f), JP))
            jpfiles[p.lower()] = p
    rep = []; stats = collections.Counter()
    for rel in sorted(game_files()):
        en = open(os.path.join(GAME, rel), 'rb').read()
        jprel = jpfiles.get(rel.lower())
        if jprel:
            jp = open(os.path.join(JP, jprel), 'rb').read()
            if os.path.basename(rel).lower() in KEEP_JP:
                m = zen(jp, True)
                if m == jp: continue
                stats['merged'] += 1; rep.append('M %s  (zen)' % rel)
                p = os.path.join(OUT, rel); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(m)
                continue
            if os.path.basename(rel).lower() in POOLS:
                m, added = merge_pool(en, jp)
                info = 'pool added %d' % added
            elif os.path.basename(rel).lower() == 'launcher.csv':
                m = merge_launcher(en, jp); info = 'launcher'
            elif is_config(rel):
                m = merge_config(rel, en); info = 'config'
            elif rel.lower().endswith('.csv'):
                m, used, added = merge_csv(en, jp, False)
                info = 'csv used %d new-rows %d' % (used, added)
            else:
                m, used = merge_txt(en, jp)
                info = 'txt used %d' % used
            if os.path.basename(rel).lower() != 'launcher.csv':   # ランチャーの表は UTF-8
                m = zen(m, rel.lower().endswith('.csv'))
            if m == jp: stats['same'] += 1; continue
            stats['merged'] += 1
            rep.append('M %s  (%s)' % (rel, info))
        elif is_config(rel):
            m = merge_config(rel, en)
            if m == en: continue
            stats['config-new'] += 1
            rep.append('C %s' % rel)
        else:
            m = b'\n'.join(asciify_code(l) for l in split_lines(en))
            if m == en: continue
            stats['ascii'] += 1
            rep.append('A %s' % rel)
        p = os.path.join(OUT, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, 'wb').write(m)
    for k, v in jpfiles.items():
        if not os.path.exists(os.path.join(GAME, v)): rep.append('J-only %s' % v); stats['jp-only'] += 1
    open(os.path.join(ROOT, 'work', 'diff_report.txt'), 'w', encoding='utf-8').write('\n'.join(rep) + '\n')
    print(dict(stats), dict(cfg_stats))
    with open(os.path.join(ROOT, 'work', 'untranslated.txt'), 'w', encoding='utf-8') as fo:
        for r, k, v in untrans: fo.write('%s\t%s\t%s\n' % (r, k.decode('latin-1'), v.decode('cp1252', 'replace')))

if __name__ == '__main__':
    main()
