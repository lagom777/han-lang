#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""unitab.h 생성기 — 유니코드 표(대소문자 짝 · 글자 구역 · 십진 숫자 · 공백)를 파이썬의 자료에서 뽑는다.

참조 구현은 대문자·소문자·글자인가·숫자·다듬기를 파이썬 str 메서드로 한다. C 가 같은 답을 내려면
같은 표가 있어야 한다 — 손으로 고른 구역 몇 개로는 대문자("é") · 글자인가("😀") · 숫자("１２") 가 달랐다.
생성물(src/unitab.h)은 커밋한다: 빌드에는 파이썬이 필요 없다.

실행: python3 tools/gen_unitab.py   (ganada-c/ 기준)
"""
import os
import sys
import unicodedata

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'src', 'unitab.h')

CPS = [cp for cp in range(0x110000) if not 0xD800 <= cp <= 0xDFFF]

up1, lo1, upm, lom = [], [], [], []
for cp in CPS:
    ch = chr(cp)
    u, l = ch.upper(), ch.lower()
    if u != ch:
        (up1 if len(u) == 1 else upm).append((cp, u))
    if l != ch:
        (lo1 if len(l) == 1 else lom).append((cp, l))


def ranges(pred):
    out, start, prev = [], None, None
    for cp in CPS:
        if pred(chr(cp)):
            if start is None:
                start = cp
            elif cp != prev + 1:
                out.append((start, prev)); start = cp
            prev = cp
    if start is not None:
        out.append((start, prev))
    return out


alpha = ranges(str.isalpha)
space = [cp for cp in CPS if chr(cp).isspace()]
zeros = []
for cp in CPS:
    ch = chr(cp)
    if unicodedata.category(ch) == 'Nd' and unicodedata.decimal(ch) == 0:
        assert all(unicodedata.category(chr(cp + d)) == 'Nd' and unicodedata.decimal(chr(cp + d)) == d for d in range(10)), hex(cp)
        zeros.append(cp)
nd_total = sum(1 for cp in CPS if unicodedata.category(chr(cp)) == 'Nd')
assert nd_total == len(zeros) * 10, (nd_total, len(zeros))     # 십진 숫자는 모두 0~9 열 묶음이다


def cstr(s):
    return '"' + ''.join('\\x%02X' % b for b in s.encode('utf-8')) + '"'


L = []
w = L.append
w('/* 자동 생성 파일 — tools/gen_unitab.py 가 만든다. 직접 수정 금지. */')
w('/* 유니코드 %s (생성에 쓴 파이썬 %d.%d) */' % (unicodedata.unidata_version, sys.version_info[0], sys.version_info[1]))
w('#ifndef GANADA_UNITAB_H')
w('#define GANADA_UNITAB_H')
w('#include <stdint.h>')
w('')
w('typedef struct { uint32_t from, to; } UniPair;')
w('typedef struct { uint32_t lo, hi; } UniRange;')
w('typedef struct { uint32_t from; const char *to; } UniMulti;')
for name, tab in (('UNI_UPPER', up1), ('UNI_LOWER', lo1)):
    w('')
    w('/* 한 글자 → 한 글자 (%d쌍, from 오름차순) */' % len(tab))
    w('static const UniPair %s[] = {' % name)
    for i in range(0, len(tab), 6):
        w('    ' + ' '.join('{0x%X,0x%X},' % (cp, ord(to)) for cp, to in tab[i:i + 6]))
    w('};')
for name, tab in (('UNI_UPPER_MULTI', upm), ('UNI_LOWER_MULTI', lom)):
    w('')
    w('/* 한 글자 → 여러 글자 (%d개, UTF-8) */' % len(tab))
    w('static const UniMulti %s[] = {' % name)
    for cp, to in tab:
        w('    {0x%X, %s},' % (cp, cstr(to)))
    w('};')
w('')
w('/* 글자(str.isalpha) 구역 %d개 */' % len(alpha))
w('static const UniRange UNI_ALPHA[] = {')
for i in range(0, len(alpha), 5):
    w('    ' + ' '.join('{0x%X,0x%X},' % r for r in alpha[i:i + 5]))
w('};')
w('')
w('/* 십진 숫자 0 의 자리 %d개 — 그 뒤 9개가 1~9 다 */' % len(zeros))
w('static const uint32_t UNI_DIGIT_ZERO[] = {')
for i in range(0, len(zeros), 10):
    w('    ' + ' '.join('0x%X,' % z for z in zeros[i:i + 10]))
w('};')
w('')
w('/* 공백(str.isspace) %d개 */' % len(space))
w('static const uint32_t UNI_SPACE[] = { ' + ' '.join('0x%X,' % c for c in space) + ' };')
w('')
w('#define UNI_COUNT(t) ((int)(sizeof(t) / sizeof((t)[0])))')
w('')
w('#endif')
with open(OUT, 'w', encoding='utf-8') as f:
    f.write('\n'.join(L) + '\n')
print('생성 완료:', OUT)
print('  대문자 %d+%d · 소문자 %d+%d · 글자 구역 %d · 숫자 묶음 %d · 공백 %d'
      % (len(up1), len(upm), len(lo1), len(lom), len(alpha), len(zeros), len(space)))
