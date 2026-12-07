#!/usr/bin/env python3
"""Extra-language text packs for Immortal Dusk (assets/txte_<dir>/*.txt).

  python3 scripts/txt_lang.py export es   # write/refresh translation templates
  python3 scripts/txt_lang.py build  es   # pack them into ux0_data/.../assets/txte_spa/
  python3 scripts/txt_lang.py test        # self-check: identity repack == original
  python3 scripts/txt_lang.py zip         # build es+pt and pack the release zip

Sources are ALWAYS the untouched English files in "Immortal Dusk_1.0.2/assets/txte/".
Templates: immortaldusk_translation/<lang>/<file>.json, a list of
{"en", "tr", "max", "w"} unique by English text; lines are separated by "\\n".
Empty "tr" = keep English.

Format (verified in libaist-jni.so: MC_knlGetResourceID / getText /
Item_Name_Parsing / string_loading):
  * The engine asks getRes() for "txt/X"; with language_chk=1 (English) the
    path becomes "txte/X". The whole file is re-read on every lookup, so a
    swapped file takes effect on the next text the game shows.
  * Entries are "#<id>\\r\\n<body>" and a body runs until the next '#' byte,
    so '#' can never appear in text. Lines are CRLF; text_parsing() treats
    '\\r' as a forced line break. Dialogue bodies (npc_talk) start with a
    9-digit + speaker-name line that is kept as-is.
  * dis_str.txt has no ids: string_loading() reads its first 190 lines into
    char[50] slots (dis_str), drawn as menu labels.
  * Fixed buffers: Item_Name/map_name/skill_name/hit_mon_name/npc_name char[30],
    main/sub_quest_name char[20], item_contents char[200], Str_Talk char[1000].
The game font is ASCII + EUC-KR (bytes >= 0x80 are Korean double-byte), so
translations are folded to ASCII on build.
"""
import json, os, re, sys, unicodedata, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'Immortal Dusk_1.0.2/assets/txte')
TPL = os.path.join(ROOT, 'immortaldusk_translation')
OUT = os.path.join(ROOT, 'ux0_data/immortaldusk/assets')
ZIP = os.path.join(ROOT, 'build/immortaldusk_vita_traduccion_ES_PT.zip')
LANG_DIR = {'es': 'txte_spa', 'pt': 'txte_por'}  # must match langs[] in source/menu.c
# Story dialogue (game_event_str, m_quest_str, s_quest_str) stays English.
FILES = ('ui dis_str item_name item_contents skill_str skill_bstr m_quest m_quest_name '
         's_quest s_quest_name map_name mon_name npc_name help tip net_serch_0 '
         'event_explain npc_talk game_event_str m_quest_str s_quest_str').split()
NAME_CAP = {'item_name': 27, 'map_name': 27, 'mon_name': 27, 'npc_name': 27,
            'm_quest_name': 17, 's_quest_name': 17}  # char[30]/char[20] incl. CRLF + NUL
DIS_LINES, DIS_NOTICE = 190, (89, 127)  # notice_str copies these two with memcpy(.., 30)
WRAPPED = ('npc_talk', 'game_event_str', 'm_quest_str', 's_quest_str')
SPEAKER = re.compile(rb'\d{9}[^\r\n]*\r\n')


# Accented letters drawn by source/accent_font.c from KS X 1001 user-defined
# codes 0xC9A1+i (same order there). Anything else is folded to ASCII.
ACCENTS = 'áéíóúàâêôãõüñçÁÉÍÓÚÀÂÊÔÃÕÜÑÇ¿¡'


def ascii_fold(s):
    s = ''.join(ch if ch in ACCENTS else ascii_fold_ch(ch) for ch in unicodedata.normalize('NFC', s))
    return s


def ascii_fold_ch(s):
    s = s.replace('¿', '').replace('¡', '').replace('º', 'o').replace('ª', 'a')
    s = s.replace('“', '"').replace('”', '"').replace('‘', "'").replace('’', "'")
    s = s.replace('…', '...').replace('–', '-').replace('—', '-')
    s = ''.join(ch for ch in unicodedata.normalize('NFKD', s) if not unicodedata.combining(ch))
    return s.encode('ascii', 'replace').decode('ascii')


def enc(s):
    """Text with ACCENTS -> game bytes (accents as 2-byte private codes)."""
    return b''.join(bytes([0xC9, 0xA1 + ACCENTS.index(ch)]) if ch in ACCENTS else ch.encode('ascii')
                    for ch in s)


def dec(b):
    return b.decode('cp949', 'replace').replace('\r\n', '\n')


def split_file(d):
    """[(prefix_bytes, core_bytes, suffix_bytes)] with b''.join == d; core is translatable."""
    segs = d.split(b'#')
    out = [(segs[0], b'', b'')]
    for s in segs[1:]:
        i = s.find(b'\r\n')
        if i < 0:
            out.append((b'#' + s, b'', b''))
            continue
        head, body = s[:i + 2], s[i + 2:]
        m = SPEAKER.match(body)
        if m:
            head, body = head + m.group(), body[m.end():]
        core = body.rstrip(b'\r\n')
        out.append((b'#' + head, core, body[len(core):]))
    return out


def dis_split(d):
    lines = d.split(b'\r\n')
    return lines[:DIS_LINES], b'\r\n'.join(lines[DIS_LINES:])


def entries(name):
    d = open(os.path.join(SRC, name + '.txt'), 'rb').read()
    out, seen = [], {}
    if name == 'dis_str':
        w = max(len(l) for l in dis_split(d)[0])
        for i, l in enumerate(dis_split(d)[0]):
            cap = 29 if i in DIS_NOTICE else 49
            if re.search(rb'[A-Za-z]{2}', l):
                e = seen.get(l)
                if e:
                    e['max'] = min(e['max'], cap)
                else:
                    seen[l] = e = {'en': dec(l), 'max': max(len(l), min(cap, w))}
                    out.append(e)
        return out
    parts = split_file(d)
    cores = [c for _, c, _ in parts if c]
    w = max(len(l) for c in cores for l in c.split(b'\r\n')) + (2 if name in NAME_CAP else 0)
    cap = NAME_CAP.get(name, 190 if name == 'item_contents' else 990)
    for _, c, _ in parts:
        if c in seen or not re.search(rb'[A-Za-z]{2}', c):
            continue
        seen[c] = e = {'en': dec(c), 'tr': '', 'max': max(len(c), cap),
                       'w': max(w, max(len(l) for l in c.split(b'\r\n')))}
        if name in WRAPPED:  # text_parsing word-wraps these, any line width is fine
            e['w'] = 990
        out.append(e)
    if name == 'skill_str':  # first line -> skill_name char[30]
        for e in out:
            e['w1'] = max(27, len(e['en'].split('\n')[0]))
    return out


def export(lang):
    for name in FILES:
        path = os.path.join(TPL, lang, name + '.json')
        old = {}
        if os.path.exists(path):
            old = {e['en']: e.get('tr', '') for e in json.load(open(path, encoding='utf-8'))}
        es = entries(name)
        for e in es:
            e['tr'] = old.get(e['en'], '')
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8') as f:
            json.dump(es, f, ensure_ascii=False, indent=1)
        print('%-15s %4d strings' % (name, len(es)))


def checked(e, warn, dis=False):
    """ASCII-folded CRLF translation bytes, or None to keep English."""
    tr = (e.get('tr') or '').strip('\n')
    if not tr.strip():
        return None
    tr = ascii_fold(tr).replace('\r\n', '\n')
    bad = '#' in tr or any(ord(ch) < 32 and ch != '\n' for ch in tr) or (dis and '\n' in tr)
    if bad:
        warn('illegal char (#, control or newline), keeping English: %r' % tr[:60])
        return None
    lines = tr.split('\n')
    if not dis and len(lines) != e['en'].count('\n') + 1:
        warn('line count %d != %d, keeping English: %r' % (len(lines), e['en'].count('\n') + 1, e['en'][:50]))
        return None
    long = [l for l in lines if len(l) > e.get('w', 999)] + \
           [l for l in lines[:1] if len(l) > e.get('w1', 999)]
    if long:
        warn('line too wide (> %d), keeping English: %r' % (e.get('w1', e.get('w')), long[0]))
        return None
    if sorted(re.findall(r'\d+', tr)) != sorted(re.findall(r'\d+', e['en'])):
        warn('numbers differ (check): %r -> %r' % (e['en'][:40], tr[:40]))
    b = enc(tr.replace('\n', '\r\n'))
    if len(b) > e['max']:
        warn('too long (%d > %d), keeping English: %r' % (len(b), e['max'], tr[:60]))
        return None
    return b


def build(lang):
    out = os.path.join(OUT, LANG_DIR[lang])
    os.makedirs(out, exist_ok=True)
    total = done = 0
    for name in FILES:
        tpl = os.path.join(TPL, lang, name + '.json')
        if not os.path.exists(tpl):
            continue
        warn = lambda m: print('  [%s/%s] %s' % (lang, name, m))
        tr = {}
        for e in json.load(open(tpl, encoding='utf-8')):
            total += 1
            b = checked(e, warn, name == 'dis_str')
            if b is not None:
                tr[e['en']] = b
                done += 1
        d = open(os.path.join(SRC, name + '.txt'), 'rb').read()
        if name == 'dis_str':
            lines, rest = dis_split(d)
            res = b'\r\n'.join(tr.get(dec(l), l) for l in lines) + b'\r\n' + rest
        else:
            res = b''.join(p + tr.get(dec(c), c) + s for p, c, s in split_file(d))
        open(os.path.join(out, name + '.txt'), 'wb').write(res)
    print('%s: %d/%d strings translated -> %s' % (lang, done, total, out))


def test():
    for name in FILES:
        d = open(os.path.join(SRC, name + '.txt'), 'rb').read()
        assert b''.join(p + c + s for p, c, s in split_file(d)) == d, name
        assert all(dec(c).encode('cp949', 'replace').replace(b'\n', b'\r\n') == c or b'\xa1' in c
                   for _, c, _ in split_file(d)), name
    lines, rest = dis_split(open(os.path.join(SRC, 'dis_str.txt'), 'rb').read())
    assert len(lines) == DIS_LINES and lines[DIS_NOTICE[0]] == b'Inventory full'
    assert ascii_fold_ch('Qué pasó') == 'Que paso'
    assert ascii_fold('¿Qué? ¡Ação! ø') == '¿Qué? ¡Ação! ?'
    assert enc('¿Sí?') == b'\xc9\xbdS\xc9\xa3?' and len(ACCENTS) == 30
    w = []
    e = {'en': 'Do you want\nto save?', 'max': 40, 'w': 12}
    assert checked(dict(e, tr='Quieres\nguardar?'), w.append) == b'Quieres\r\nguardar?'
    assert checked(dict(e, tr='Quieres guardar?'), w.append) is None  # line count
    assert checked(dict(e, tr='Quieres guardar\nahora?'), w.append) is None  # width
    print('ok')


def make_zip():
    for lang in LANG_DIR:
        build(lang)
    os.makedirs(os.path.dirname(ZIP), exist_ok=True)
    with zipfile.ZipFile(ZIP, 'w', zipfile.ZIP_DEFLATED) as z:
        for d in LANG_DIR.values():
            for f in sorted(os.listdir(os.path.join(OUT, d))):
                if not f.startswith('.'):
                    z.write(os.path.join(OUT, d, f), 'immortaldusk/assets/%s/%s' % (d, f))
        z.writestr('LEEME.txt',
                   'Copiar la carpeta immortaldusk/ a ux0:data/ (fusionar).\r\n'
                   'Elegir idioma: Start+Select > Text language (ESPANOL / PORTUGUES).\r\n')
    print('zip ->', ZIP)


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'test':
        test()
    elif cmd == 'zip':
        make_zip()
    elif cmd in ('export', 'build') and len(sys.argv) > 2 and sys.argv[2] in LANG_DIR:
        globals()[cmd](sys.argv[2])
    else:
        sys.exit(__doc__)
