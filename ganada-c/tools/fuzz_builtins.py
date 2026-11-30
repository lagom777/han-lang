#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""내장 함수 차분 퍼즈 — 같은 무작위 식을 가나다.py(정답지)와 C 인터프리터에 돌려 결과를 맞대 본다.

골든 코퍼스는 사람이 떠올린 입력만 본다. 여기서는 내장 함수마다 인자를 무작위로 골라(맞는 타입이
대부분, 가끔 엉뚱한 타입·경계값) 두 구현의 출력이 갈리는 곳을 찾는다.

    python3 tools/fuzz_builtins.py [프로그램 수=200] [첫 씨앗=1] [함수 이름 …]

  · 프로그램 하나에 식 40개. 식마다 시도/잡기로 감싸서 값 또는 오류를 한 줄로 찍는다.
  · 같은 것으로 치는 경우: 출력이 글자까지 같다 / 둘 다 내장 함수 안에서 난 오류다
    ('함수' 호출 오류: … 의 뒷부분은 구현마다 문구가 다르다).
  · 알려진 한계로 세는 경우: C 는 "정수 범위(64비트)" 오류, 파이썬은 큰 정수 결과.
    NaN 이 낀 정렬(순서가 정해지지 않아 알고리즘마다 다르다).
  · 그 밖의 차이는 전부 찍고 종료코드 1.
  · 인자를 빼먹은 호출은 만들지 않는다: 참조 구현은 빠진 인자를 실제로 읽을 때만 오류라서
    (그룹화([]) 는 {}) 늘 오류인 C 와 다르고, 그건 알고 둔 차이다.
환경변수: GANADA_BIN (기본 ./ganada) · GANADA_FUZZ_NOLIMIT=1 (메모리 한도 3GB 를 걸지 않는다 —
ASan 바이너리는 가상 주소를 크게 잡아서 한도 아래에서 뜨지 못한다) · GANADA_FUZZ_TIMEOUT (초, 기본 20)

메모리 검사와 함께 돌리려면:
    ASAN_OPTIONS=detect_stack_use_after_return=0:detect_leaks=0 GANADA_GC_STRESS=1 \
    GANADA_FUZZ_NOLIMIT=1 GANADA_FUZZ_TIMEOUT=120 GANADA_BIN=./ganada-asan python3 tools/fuzz_builtins.py 50
"""
import os
import random
import re
import resource
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))   # ganada-c/
REPO = os.path.dirname(ROOT)
PY = os.path.join(REPO, '가나다.py')
BIN = os.environ.get('GANADA_BIN', os.path.join(ROOT, 'ganada'))
PER_PROGRAM = 40
MEM_LIMIT = 3 << 30
NOLIMIT = os.environ.get('GANADA_FUZZ_NOLIMIT') == '1'
TIMEOUT = int(os.environ.get('GANADA_FUZZ_TIMEOUT', '20'))

INTS = ['0', '1', '2', '3', '5', '7', '10', '-1', '-2', '-7', '100', '12345', '1000000',
        '2147483648', '9007199254740992', '9007199254740993', '9223372036854775807',
        '(-9223372036854775807 - 1)', '-9223372036854775807']
SMALL = ['0', '1', '2', '3', '4', '-1', '-2', '5', '10']
# 지수 표기(1e10) 리터럴은 없다 — 큰 수·무한·NaN 은 머리말에서 셈으로 만든 변수를 쓴다
FLOATS = ['0.5', '1.5', '2.5', '-0.5', '-1.5', '0.1', '0.25', '3.0', '100.0', '1.0', '0.0', '2.675',
          '10000000000.0', '10000000000000000.0', '10000000000000000000000.0', '큰수', '0.00001',
          '123456.789', '-0.0', '9007199254740993.0', '0.000001', '1234567.5']
ODD_NUM = ['무한', '(-무한)', '(무한 - 무한)', '참', '거짓']    # NaN 은 쓸 때마다 새로 만든다(같은 객체면 파이썬은 같다고 본다)
STRS = ['""', '"a"', '"abc"', '"banana"', '"가나다"', '"Hello World"', '"  공백  "', '"a,b,c"',
        '"줄1\\n줄2\\r\\n줄3"', '"ABC def"', '"가"', '"x"', '"an"', '"다"', '","', '" "', '"\\t"',
        '"12"', '"3.5"', '"-7"', '"1e3"', '"0"', '"hello"', '"l"', '"😀"', '"가나다라마바사"']
NUMSTRS = ['"12"', '"3.5"', '"-7"', '" 42 "', '"1e3"', '"1_000"', '"+5"', '".5"', '"5."', '"0x10"',
           '"１２"', '"٣"', '"inf"', '"-inf"', '"nan"', '"Infinity"', '"1,000"', '""', '"abc"',
           '"99999999999999999999"', '"1e400"', '"2.5"', '"0.5"', '"-0.5"', '"1__0"', '"_1"', '"1e"']
UNI = ['"é"', '"É"', '"ß"', '"İ"', '"ǅ"', '"Σ"', '"ΑΣ"', '"ΑΣ Β"', '"σ"', '"µ"', '"Ⅳ"', '"ⅳ"',
       '"ǆ"', '"ÀÉÎ"', '"straße"', '"ｆｕｌｌ"', '"한글Abc"', '"٣"', '"１２"', '"😀"', '"\\u00a0"',
       '"가 나"', '"a1"', '"中文"', '"ñ"', '"Ω"', '"ω"', '"ﬁ"', '"ŉ"']
FN1 = ['람다(x) { 반환 x * 2 }', '람다(x) { 반환 x }', '람다(x) { 반환 -x }', '람다(x) { 반환 "" + x }',
       '람다(x) { 반환 길이("" + x) }', '람다(x) { 반환 x % 3 }', '람다(x) { 반환 [x] }',
       '람다(x) { 반환 없음 }', '람다(x) { 반환 x + 0.5 }']
FNP = ['람다(x) { 반환 x > 1 }', '람다(x) { 반환 x }', '람다(x) { 반환 참 }', '람다(x) { 반환 거짓 }',
       '람다(x) { 반환 x == 2 }', '람다(x) { 반환 길이("" + x) > 1 }', '람다(x) { 반환 x % 2 == 0 }']
FN2 = ['람다(a, b) { 반환 a + b }', '람다(a, b) { 반환 a * b }', '람다(a, b) { 반환 b }',
       '람다(a, b) { 반환 "" + a + b }', '람다(a, b) { 반환 [a, b] }']
COLORS = ['"빨강"', '"초록"', '"노랑"', '"파랑"', '"자주"', '"청록"', '"회색"', '"굵게"', '"보라"', '""']
HTML = ['글("a<b & c")', '글("제목", 1)', '목록(["x", "<y>"])', '연결("/a?b=1&c=2", "글 \'따옴표\'")',
        '입력폼("/등록", ["이름", "내<용"])', '"<b>굵게</b>"', '"보통 글"', '글(글("겹침"))']
FNI = ['람다(i) { 반환 i * i }', '람다(i) { 반환 "" + i }', '람다(i) { 반환 [i] }', '람다(i) { 반환 없음 }']


def pick(r, xs):
    return xs[r.randrange(len(xs))]


def g_int(r):
    return pick(r, INTS)


def g_small(r):
    return pick(r, SMALL)


def g_num(r):
    k = r.random()
    if k < 0.45:
        return pick(r, INTS)
    if k < 0.9:
        return pick(r, FLOATS)
    return pick(r, ODD_NUM)


def g_str(r):
    return pick(r, UNI) if r.random() < 0.15 else pick(r, STRS)


def g_nlist(r):
    n = r.randrange(0, 6)
    if r.random() < 0.5:
        return '[' + ', '.join(pick(r, SMALL + ['1.5', '2.5', '0.5']) for _ in range(n)) + ']'
    return '[' + ', '.join(g_num(r) for _ in range(n)) + ']'


def g_slist(r):
    return '[' + ', '.join(g_str(r) for _ in range(r.randrange(0, 5))) + ']'


def g_scalar(r):
    k = r.random()
    if k < 0.4:
        return g_num(r)
    if k < 0.8:
        return g_str(r)
    return pick(r, ['참', '거짓', '없음'])


def g_mlist(r):
    return '[' + ', '.join(g_scalar(r) for _ in range(r.randrange(0, 6))) + ']'


def g_llist(r):
    return '[' + ', '.join(pick(r, [g_nlist, g_slist, g_mlist])(r) for _ in range(r.randrange(0, 4))) + ']'


def g_list(r):
    k = r.random()
    if k < 0.45:
        return g_nlist(r)
    if k < 0.65:
        return g_slist(r)
    if k < 0.9:
        return g_mlist(r)
    return g_llist(r)


def g_key(r):
    k = r.random()
    if k < 0.6:
        return pick(r, ['"가"', '"나"', '"다"', '"a"', '"b"', '"키"', '"이름"', '""'])
    if k < 0.9:
        return pick(r, ['1', '2', '0', '-1', '1.0', '2.5', '참', '거짓', '없음'])
    return pick(r, ['[1]', '{}', '9007199254740993', '9007199254740992.0'])


def g_dict(r):
    return '{' + ', '.join(g_key(r) + ': ' + g_scalar(r) for _ in range(r.randrange(0, 4))) + '}'


def g_seq(r):
    k = r.random()
    if k < 0.6:
        return g_list(r)
    if k < 0.85:
        return g_str(r)
    return g_dict(r)


def g_any(r):
    k = r.random()
    if k < 0.3:
        return g_num(r)
    if k < 0.5:
        return g_str(r)
    if k < 0.75:
        return g_list(r)
    if k < 0.87:
        return g_dict(r)
    if k < 0.95:
        return pick(r, ['참', '거짓', '없음'])
    return pick(r, FN1)


GEN = {
    'I': g_int, 'i': g_small, 'N': g_num, 'S': g_str, 'L': g_nlist, 'T': g_slist, 'M': g_mlist,
    'LL': g_llist, 'A': g_list, 'D': g_dict, 'Q': g_seq, 'X': g_any, 'K': g_key,
    'NS': lambda r: pick(r, NUMSTRS), 'U': lambda r: pick(r, UNI),
    'F1': lambda r: pick(r, FN1), 'FP': lambda r: pick(r, FNP), 'F2': lambda r: pick(r, FN2),
    'FI': lambda r: pick(r, FNI), 'C': lambda r: pick(r, COLORS), 'H': lambda r: pick(r, HTML),
}

# 함수 → 인자 꼴 후보들. 순수 함수만(파일·네트워크·시계·무작위·입력 제외).
SIGS = {
    '길이': ['Q', 'X'], '숫자': ['NS', 'N', 'X'], '합': ['L', 'A', 'Q'], '평균': ['L', 'A', 'Q'],
    '중앙값': ['L', 'A', 'Q'], '표준편차': ['L', 'A'], '최빈값': ['A', 'Q'], '정규화': ['L', 'A'],
    '정렬': ['A', 'A X', 'Q', 'L 참'], '상위': ['A i', 'A', 'Q i', 'L N'], '최대': ['A', 'Q'], '최소': ['A', 'Q'],
    '범위': ['i', 'i i', 'i i i', 'I I I', 'N N N', 'N'], '간격': ['N N i', 'N N', 'i i i', 'X X i'],
    '나누기': ['S', 'S S', 'S X', 'U'], '줄나누기': ['S', 'X', ''], '위치': ['S S', 'X X'],
    '합치기': ['A S', 'A', 'Q S', 'A X'], '거꾸로': ['A', 'S', 'U', 'X'],
    '대문자': ['S', 'U', 'X'], '소문자': ['S', 'U', 'X'], '다듬기': ['S', 'U', 'X'],
    '왼다듬기': ['S', 'U'], '오른다듬기': ['S', 'U'], '말줄임': ['S i', 'S', 'X N', 'U i'],
    '바꾸기': ['S S S', 'U S S', 'S X S'], '포함': ['Q X', 'S S', 'A X', 'D K'],
    '시작': ['S S', 'S X'], '끝': ['S S', 'S X'],
    '숫자인가': ['NS', 'X', 'N', ''], '글자인가': ['S', 'U', 'X', ''], '공백인가': ['S', 'U', 'X', ''],
    '타입': ['X'], '절댓값': ['N', 'X'], '반올림': ['N', 'N i', 'N N', 'NS', 'NS i', 'X X', 'N I'],
    '천단위': ['N', 'X'], '사이값': ['N N N', 'X X X', 'S S S'],
    '최대공약수': ['I I', 'N N', 'i i'], '최소공배수': ['I I', 'N N', 'i i'],
    '올림': ['N', 'X'], '내림': ['N', 'X'], '제곱근': ['N', 'X'],
    '거듭제곱': ['N i', 'i i', 'N N', 'X X'],
    '키들': ['D', 'X'], '값들': ['D', 'X'], '항목들': ['D', 'X'],
    '사전만들기': ['A A', 'Q Q', 'T L'], '값얻기': ['D K', 'D K X', 'X K'], '키있나': ['D K', 'X K'],
    '제이슨문자열': ['X', 'X i', 'D i', 'A N'],
    '변환': ['A F1', 'Q F1'], '생성': ['i FI', 'N FI'], '거르기': ['A FP', 'Q FP'], '분할': ['A FP', 'Q FP'],
    '그룹화': ['A F1', 'Q F1'], '접기': ['A X F2', 'Q X F2'], '서식': ['S X', 'S X X', 'S', 'X X', ''],
    '정렬기준': ['A F1', 'A F1 X', 'Q F1'], '상위기준': ['A i F1', 'Q i F1', 'A N F1'],
    '최대기준': ['A F1', 'Q F1'], '최소기준': ['A F1', 'Q F1'],
    '찾기': ['A FP', 'Q FP'], '있나': ['A FP', 'Q FP'], '모두': ['A FP', 'Q FP'],
    '고유': ['A', 'Q'], '개수': ['A X', 'S S', 'Q X'], '빈도': ['A', 'Q'],
    '묶음': ['A i', 'Q i', 'A N'], '평탄화': ['LL', 'A', 'Q'], '묶기': ['A A', 'Q Q'],
    '누적합': ['L', 'A'], '누적곱': ['L', 'A'], '회전': ['A i', 'A', 'Q i', 'A I'],
    '전치': ['LL', 'A', 'Q'], '병합': ['D D', 'D', 'D D D', 'X X', ''],
    '왼쪽채우기': ['X i', 'X i S', 'S N X'], '오른쪽채우기': ['X i', 'X i S'], '가운데채우기': ['X i', 'X i S'],
    '교집합': ['A A', 'Q Q'], '합집합': ['A A', 'Q Q'], '차집합': ['A A', 'Q Q'],
    '문서': ['S H', 'S H H', 'X X', 'S', ''], '글': ['X', 'S i', 'H', 'X N', ''], '목록': ['A', 'T', 'X', ''],
    '연결': ['S S', 'S', 'X X', 'S H', ''], '입력폼': ['S T', 'S T S', 'S A X', 'S X', 'S', ''],
    '색칠': ['X C', 'S C', 'X X'], '날짜시간': ['I', 'i', 'N'], '발생': ['X', 'S', ''],
}
JSON_TEXT = ['1', '-0', '1.5', '1e5', '1E+2', '01', '1.', '.5', '-', '+1', 'NaN', 'Infinity', '-Infinity',
             'true', 'false', 'null', '"a"', '[1, 2]', '{"a": 1}', '[1,]', '{"a":1,"a":2}', '',
             '99999999999999999999', '1e999', '[[]]', '{"가": [1, {"나": null}]}', '"\\u00e9"', '  3  ',
             '123456789012345678901234567890123456789012345678901234567890.5', '-1.0e-2', '0.1e1', '1e',
             '"\\ud83d\\ude00"', '[1 2]', '{1: 2}', 'nan', "'a'", '0x10', '1_0', '2.0', '-0.0']

SORTING = {'정렬', '상위', '중앙값', '정렬기준', '상위기준'}
PRELUDE = '''큰수 = 거듭제곱(10.0, 300)
무한 = 큰수 * 큰수
함수 갈래(오류) {
    만약 포함(오류, "정수 범위(64비트)") { 반환 "!정수범위" }
    만약 포함(오류, "' 호출 오류: ") { 반환 "!호출오류" }
    만약 포함(오류, "제이슨파싱 오류: ") { 반환 "!호출오류" }
    만약 포함(오류, "메모리가 부족합니다") { 반환 "!호출오류" }
    반환 "!" + 오류
}
'''


def gen_expr(r, names):
    name = pick(r, names)
    if name == '제이슨파싱':
        t = pick(r, JSON_TEXT).replace('\\', '\\\\').replace('"', '\\"')
        return '제이슨파싱("%s")' % t
    if name == '연산':
        op = pick(r, ['+', '-', '*', '/', '%', '==', '!=', '<', '>', '<=', '>='])
        return '(%s %s %s)' % (g_any(r), op, g_any(r))
    if name == '색인':
        return pick(r, ['(%s)[%s]' % (g_seq(r), g_key(r)), '(%s)[%s]' % (g_seq(r), g_small(r)),
                        '(%s)[%s:%s]' % (g_seq(r), g_small(r), g_small(r))])
    sig = pick(r, SIGS[name]).split()
    args = []
    for k in sig:
        if k not in GEN:                # 글자 그대로 넣는 인자(참 등)
            args.append(k)
            continue
        if r.random() < 0.08:
            k = 'X'
        args.append(GEN[k](r))
    return '%s(%s)' % (name, ', '.join(args))


def gen_program(seed, names):
    r = random.Random(seed)
    exprs = [gen_expr(r, names) for _ in range(PER_PROGRAM)]
    lines = [PRELUDE]
    for k, e in enumerate(exprs):
        lines.append('시도 { 출력("@@%d", %s) } 잡기(오류) { 출력("@@%d", 갈래(오류)) }' % (k, e, k))
    return exprs, '\n'.join(lines) + '\n'


def limit():
    resource.setrlimit(resource.RLIMIT_AS, (MEM_LIMIT, MEM_LIMIT))


def run(cmd, env=None, limited=True):
    try:
        p = subprocess.run(cmd, capture_output=True, timeout=TIMEOUT, env=env,
                           preexec_fn=limit if limited else None)
    except subprocess.TimeoutExpired:
        return None, 'timeout', ''
    return p.returncode, p.stdout.decode('utf-8', 'replace'), p.stderr.decode('utf-8', 'replace')


def split(out):
    parts = re.split(r'(?m)^@@(\d+)(?: |$)', out)
    return {int(parts[i]): parts[i + 1].rstrip('\n') for i in range(1, len(parts) - 1, 2)}


def main(argv):
    count = int(argv[1]) if len(argv) > 1 else 200
    first = int(argv[2]) if len(argv) > 2 else 1
    names = argv[3:] or (list(SIGS) + ['제이슨파싱', '연산', '색인'])
    cenv = dict(os.environ, GANADA_FORCE_INTERP='1')
    diffs = known = same = skipped = 0
    by_fn = {}
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, '퍼즈.ㄱㄴㄷ')
        for seed in range(first, first + count):
            exprs, src = gen_program(seed, names)
            with open(path, 'w', encoding='utf-8') as f:
                f.write(src)
            prc, pout, perr = run([sys.executable, PY, '실행', path])
            if prc is None:
                skipped += 1            # 정답지가 못 끝낸 프로그램(큰 정수 거듭제곱 등)은 견줄 수 없다
                continue
            crc, cout, cerr = run([BIN, '실행', path], cenv, not NOLIMIT)
            if crc is None:
                diffs += 1
                print('--- 씨앗 %d: C 가 %d초 안에 끝나지 않았다' % (seed, TIMEOUT))
                continue
            if crc not in (0, 1) or (crc != prc):
                diffs += 1
                print('--- 씨앗 %d: 종료코드 파이썬 %s · C %s\n    C stderr: %s' % (seed, prc, crc, cerr.strip()[-300:]))
            pm, cm = split(pout), split(cout)
            for k, e in enumerate(exprs):
                a, b = pm.get(k), cm.get(k)
                if a == b:
                    same += 1
                    continue
                if b == '!정수범위' and a is not None:
                    known += 1
                    continue
                if e.split('(')[0] in SORTING and '무한' in e:
                    known += 1          # NaN 이 끼면 순서가 정해지지 않는다(정렬 알고리즘마다 다르다)
                    continue
                diffs += 1
                fn = e.split('(')[0] or '연산'
                by_fn[fn] = by_fn.get(fn, 0) + 1
                print('--- 씨앗 %d #%d: %s\n    파이썬: %s\n    C     : %s'
                      % (seed, k, e, repr(a)[:300], repr(b)[:300]))
    print('\n같음 %d · 알려진 한계 %d · 건너뜀 %d · 차이 %d' % (same, known, skipped, diffs))
    if by_fn:
        print('함수별 차이: ' + ', '.join('%s %d' % kv for kv in sorted(by_fn.items(), key=lambda kv: -kv[1])))
    return 1 if diffs else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
