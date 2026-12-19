#!/usr/bin/env python3
"""000400000011D700.txt (Gatewayチートマネージャ形式) → source/cheat_data.cpp / cheat_data.hpp を生成する。
使い方: python3 tools/convert.py <チートファイル> [出力ディレクトリ(既定: source)]
未対応コードを含むチートは出力せず、UNSUPPORTED.txt に一覧を書き出す。"""
import re, sys, os

SRC = sys.argv[1]
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '..', 'source')

COLOR = re.compile(r'~#[0-9A-Fa-f]{6}~')
PUA = re.compile('[\ue000-\uf8ff]')
CODE = re.compile(r'^([0-9A-Fa-f]{8}) ([0-9A-Fa-f]{8})$')

def clean(s):
    s = COLOR.sub('', s)
    s = PUA.sub('', s)
    return s.strip()

def parse(path):
    lines = open(path, encoding='utf-8').read().replace('\r\n', '\n').split('\n')
    nodes = []      # dict: kind(folder/entry), depth, name, note, codes
    depth = 0
    cur = None      # 直前のノード(説明 {} の付け先)
    i = 0
    while i < len(lines):
        s = lines[i].strip()
        if re.match(r'^\[\+\+.*\+\+\]$', s):
            cur = dict(kind='folder', depth=depth, name=clean(s[3:-3]), note='', codes=[])
            nodes.append(cur); depth += 1
        elif s == '[--]':
            depth -= 1; cur = None
        elif re.match(r'^\[.*\]$', s):
            cur = dict(kind='entry', depth=depth, name=clean(s[1:-1]), note='', codes=[])
            nodes.append(cur)
        elif s.startswith('{'):
            if cur is not None:
                txt = s[1:-1] if s.endswith('}') else s[1:]
                txt = clean(txt).replace('\\n', '\n')
                cur['note'] = (cur['note'] + '\n' + txt).strip('\n') if cur['note'] else txt
        elif CODE.match(s) and cur is not None and cur['kind'] == 'entry':
            a, b = s.split()
            cur['codes'].append((int(a, 16), int(b, 16)))
        i += 1
    return nodes

def supported(codes):
    """未対応オペコードがあれば理由を返す。なければ None。"""
    j = 0
    while j < len(codes):
        a, b = codes[j]
        op = a >> 28
        if op == 0xE:
            lines = (b + 7) // 8
            if b > 0x1000 or j + 1 + lines > len(codes):
                return 'E patch length'
            j += 1 + lines
            continue
        if op == 0xF:
            return 'F%X' % ((a >> 24) & 0xF)
        if op == 0xD and ((a >> 24) & 0xF) in (0xE, 0xF):
            return 'D%X' % ((a >> 24) & 0xF)
        j += 1
    return None

def cstr(s):
    out = []
    for ch in s:
        if ch == '\\': out.append('\\\\')
        elif ch == '"': out.append('\\"')
        elif ch == '\n': out.append('\\n')
        elif ord(ch) < 0x20: out.append(' ')
        elif ch == '?': out.append('\\?')   # トライグラフ回避
        else: out.append(ch)
    return '"' + ''.join(out) + '"'

def main():
    nodes = parse(SRC)
    # 最上位の "MH4G ver.x" フォルダは透過(1段浅くする)
    shift = 0
    if nodes and nodes[0]['kind'] == 'folder' and nodes[0]['depth'] == 0 and all(n['depth'] >= 1 for n in nodes[1:]):
        nodes = nodes[1:]; shift = 1

    unsupported = []
    for n in nodes:
        n['depth'] -= shift
        if n['kind'] == 'entry':
            n['bad'] = supported(n['codes'])
            if n['bad']:
                unsupported.append(n)
    # 未対応チートを除外
    keep = [n for n in nodes if not (n['kind'] == 'entry' and n.get('bad'))]
    # 中身が空になったフォルダを除外(後ろから見て、次のノードが自分より深くなければ空)
    changed = True
    while changed:
        changed = False
        for idx in range(len(keep) - 1, -1, -1):
            n = keep[idx]
            if n['kind'] == 'folder':
                nxt = keep[idx + 1] if idx + 1 < len(keep) else None
                if nxt is None or nxt['depth'] <= n['depth']:
                    del keep[idx]; changed = True; break

    words = []
    rows = []
    for n in keep:
        start = len(words)
        for a, b in n['codes']:
            words += [a, b]
        rows.append((n, start, len(words) - start))

    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, 'cheat_data.hpp'), 'w', encoding='utf-8') as f:
        f.write('// 自動生成: tools/convert.py\n#pragma once\n#include <cstdint>\n#include <cstddef>\n\n'
                'struct CheatNode\n{\n    const char *name;\n    const char *note;\n    uint16_t depth;   // 0 = 最上位\n'
                '    uint8_t isFolder;\n    uint32_t start;   // kCheatWords 内の開始位置\n    uint32_t count;   // 32bit語数\n};\n\n'
                'extern const uint32_t kCheatWords[];\nextern const CheatNode kCheatNodes[];\nextern const size_t kCheatNodeCount;\n')
    with open(os.path.join(OUT, 'cheat_data.cpp'), 'w', encoding='utf-8') as f:
        f.write('// 自動生成: tools/convert.py (編集しない)\n#include "cheat_data.hpp"\n\nconst uint32_t kCheatWords[] = {\n')
        for i in range(0, len(words), 8):
            f.write('    ' + ', '.join('0x%08X' % w for w in words[i:i + 8]) + ',\n')
        if not words: f.write('    0,\n')
        f.write('};\n\nconst CheatNode kCheatNodes[] = {\n')
        for n, start, cnt in rows:
            f.write('    { %s, %s, %d, %d, %d, %d },\n' % (cstr(n['name']), cstr(n['note']), n['depth'],
                    1 if n['kind'] == 'folder' else 0, start, cnt))
        f.write('};\n\nconst size_t kCheatNodeCount = sizeof(kCheatNodes) / sizeof(kCheatNodes[0]);\n')

    total = sum(1 for n in nodes if n['kind'] == 'entry')
    conv = sum(1 for n, _, _ in rows if n['kind'] == 'entry')
    rep = os.path.join(os.path.dirname(os.path.abspath(OUT)), 'UNSUPPORTED.txt')
    with open(rep, 'w', encoding='utf-8') as f:
        f.write('変換できなかったチート(%d/%d)\n' % (len(unsupported), total))
        for n in unsupported:
            f.write('- %s  [未対応: %s]\n' % (n['name'], n['bad']))
    print('entries: %d, converted: %d, unsupported: %d, words: %d' % (total, conv, len(unsupported), len(words)))

main()
