#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""C 구현 컨포먼스 하니스.

모드:
  tests    tests/test_han.py 에서 run(src)==expected / 오류 부분문자열 검사를 AST로 추출해 C 바이너리에 적용
  examples examples/*.ㄱㄴㄷ 를 파이썬 구현과 C 구현 양쪽으로 실행해 stdout 비교
  ai       AI 함수를 로컬 모의 서버로 돌려 두 구현의 출력과 보낸 요청(본문·인증 헤더)을 비교
  all      모두 (기본)

실행: python3 tools/conform.py [tests|examples|ai|all] [-v] [--bin ./ganada]
"""
import argparse
import ast
import http.server
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))   # ganada-c/
REPO = os.path.dirname(ROOT)                                          # ganada-lang/
PY_INTERP = os.path.join(REPO, '가나다.py')
TEST_FILE = os.path.join(REPO, 'tests', 'test_han.py')
EXAMPLES = os.path.join(REPO, 'examples')

# 서버(로 요청을 계속 받는 예제는 스스로 끝나지 않아 stdout 대조가 불가능하다
# (파이썬·C 양쪽 다 timeout). v1 미지원이던 자료열기·저장소(·거래( 는 C 에 구현됐다.
SERVER_BLOCKING = re.compile(r'서버\(')

# 무작위 결과라 stdout 비교가 불가능한 예제
NONDETERMINISTIC = {'random.ㄱㄴㄷ'}

# 개발하는 컴퓨터에 진짜 AI 키가 설정돼 있어도 검사는 부르지 않는다(돈이 들고 답이 매번 다르다)
for _키 in ('ANTHROPIC_API_KEY', 'OPENAI_API_KEY'):
    os.environ.pop(_키, None)


# ------------------------------------------------------------- 추출
def const_str(node):
    return node.value if isinstance(node, ast.Constant) and isinstance(node.value, str) else None


def extract_cases(path):
    """(이름, 종류, 소스, 기대값) 목록. 종류: 'stdout' | 'error_contains'"""
    with open(path, encoding='utf-8') as f:
        tree = ast.parse(f.read())
    cases = []

    def expected_of_run_call(call):
        if isinstance(call.func, ast.Name) and call.func.id == 'run' and len(call.args) == 1:
            return const_str(call.args[0])
        return None

    class V(ast.NodeVisitor):
        def __init__(self):
            self.fn = '?'

        def visit_FunctionDef(self, node):
            if node.name.startswith('test'):
                old = self.fn
                self.fn = node.name
                self.generic_visit(node)
                self.fn = old

        def visit_Compare(self, node):
            # run("src") == "expected"
            if isinstance(node.left, ast.Call) and len(node.ops) == 1 and isinstance(node.ops[0], ast.Eq):
                src = expected_of_run_call(node.left)
                exp = const_str(node.comparators[0]) if node.comparators else None
                if src is not None and exp is not None:
                    cases.append((self.fn, 'stdout', src, exp))
            self.generic_visit(node)

        def visit_Try(self, node):
            # try: run("src"); assert False ...  except ...: assert '부분' in str(e)
            src = None
            for st in node.body:
                if isinstance(st, ast.Expr) and isinstance(st.value, ast.Call):
                    src = expected_of_run_call(st.value) or src
            if src:
                for h in node.handlers:
                    for st in ast.walk(h):
                        if (isinstance(st, ast.Compare) and len(st.ops) == 1 and isinstance(st.ops[0], ast.In)
                                and isinstance(st.left, ast.Constant) and isinstance(st.left.value, str)):
                            cases.append((self.fn, 'error_contains', src, st.left.value))
            self.generic_visit(node)

    V().visit(tree)
    return cases


# ------------------------------------------------------------- 실행
def run_c(binary, src, timeout=15, cwd=None, stdin_data=None):
    # 파이썬 run() 헬퍼와 동일 조건: 기준 디렉터리 상대경로(가져오기/모듈) + HAN_TEST_VAR
    cwd = cwd or REPO
    with tempfile.NamedTemporaryFile('w', suffix='.ㄱㄴㄷ', delete=False, encoding='utf-8',
                                     dir=cwd) as f:
        f.write(src)
        path = f.name
    env = dict(os.environ, HAN_TEST_VAR='값123')
    try:
        kw = dict(capture_output=True, text=True, timeout=timeout, cwd=cwd, env=env)
        if stdin_data is None:
            kw['stdin'] = subprocess.DEVNULL
        else:
            kw['input'] = stdin_data
        p = subprocess.run([binary, '실행', path], **kw)
        return p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired:
        return None, 'TIMEOUT', -1
    finally:
        os.unlink(path)


def run_py(src, timeout=30, cwd=None):
    with tempfile.NamedTemporaryFile('w', suffix='.ㄱㄴㄷ', delete=False, encoding='utf-8',
                                     dir=cwd or REPO) as f:
        f.write(src)
        path = f.name
    try:
        p = subprocess.run([sys.executable, PY_INTERP, '실행', path], capture_output=True, text=True,
                           timeout=timeout, cwd=cwd or REPO, stdin=subprocess.DEVNULL)
        return p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired:
        return None, 'TIMEOUT', -1
    finally:
        os.unlink(path)


# ------------------------------------------------------------- 모드
def mode_tests(binary, verbose):
    cases = extract_cases(TEST_FILE)
    passed = failed = 0
    fails = []
    for name, kind, src, expect in cases:
        out, err, rc = run_c(binary, src)
        if kind == 'stdout':
            ok = out == expect
        else:
            ok = expect in (err or '') or expect in (out or '')
        if not ok and '입력(' in src:
            # 입력() 케이스는 stdin 조건(EOF vs 빈 줄)을 추출할 수 없어 빈 줄로 재시도
            out, err, rc = run_c(binary, src, stdin_data='\n')
            ok = (out == expect) if kind == 'stdout' else (expect in (err or '') or expect in (out or ''))
        if ok:
            passed += 1
        else:
            failed += 1
            fails.append((name, kind, src, expect, out, err))
    print(f'[tests] {passed}/{passed + failed} 통과 (추출 케이스 {len(cases)}개)')
    if verbose or fails:
        for name, kind, src, expect, out, err in fails[:15]:
            print(f'  FAIL {name} [{kind}]')
            print(f'    src: {src[:120]!r}')
            print(f'    기대: {expect[:120]!r}')
            print(f'    stdout: {(out or "")[:120]!r}')
            print(f'    stderr: {(err or "")[:200]!r}')
    return failed


def mode_examples(binary, verbose):
    files = sorted(f for f in os.listdir(EXAMPLES) if f.endswith('.ㄱㄴㄷ'))
    passed = failed = skipped = 0
    fails = []
    for fn in files:
        path = os.path.join(EXAMPLES, fn)
        with open(path, encoding='utf-8') as f:
            src = f.read()
        if SERVER_BLOCKING.search(src) or fn in NONDETERMINISTIC:
            skipped += 1
            continue
        with tempfile.TemporaryDirectory() as td:
            py_out, py_err, py_rc = run_py(src, cwd=td)
            c_out, c_err, c_rc = run_c(binary, src, cwd=td)
        if py_rc != 0:                      # 파이썬 측도 실패하는 예제는 기준 부재
            skipped += 1
            continue
        if c_out == py_out and c_rc == 0:
            passed += 1
        else:
            failed += 1
            fails.append((fn, py_out, py_err, c_out, c_err, c_rc))
    print(f'[examples] {passed} 일치 / {failed} 불일치 / {skipped} 스킵 (서버·무작위·기준 실패)')
    for fn, py_out, py_err, c_out, c_err, c_rc in fails[:15]:
        print(f'  FAIL {fn}')
        print(f'    py stdout: {(py_out or "")[:150]!r}')
        print(f'    C  stdout: {(c_out or "")[:150]!r}  rc={c_rc}')
        print(f'    C  stderr: {(c_err or "")[:200]!r}')
    return failed


# AI 함수: 진짜 서비스 대신 모의 서버. 물음에 든 표시(#이름)로 어떤 응답을 줄지 고른다.
클로드길, 지피티길 = '/v1/messages', '/chat/completions'


def _답(글, 까닭들=('end_turn', 'stop'), **더):    # → 회사마다 다른 꼴의 응답 본문 {길: 글}
    조각 = [{'type': 'thinking', 'thinking': '', 'signature': 'c2ln'}]          # Claude 는 생각 조각이 먼저 온다
    if 글:
        조각 += [{'type': 'text', 'text': 글[:3]}, {'type': '새로운꼴', 'text': '글 조각이 아니다'}, {'type': 'text', 'text': 글[3:]}]
    return {클로드길: json.dumps(dict(더, type='message', role='assistant', stop_reason=까닭들[0], content=조각), ensure_ascii=False),
            지피티길: json.dumps(dict(더, choices=[{'index': 0, 'finish_reason': 까닭들[1], 'message': {
                'role': 'assistant', 'content': 글, 'refusal': None}}]), ensure_ascii=False)}


AI_REPLIES = {                      # 표시 → (상태, 본문 또는 {길: 본문})
    '#보통': (200, _답('안녕하세요! "반가워요" \\ 끝\n둘째 줄 😀')),
    '#이스케이프': (200, {k: json.dumps(json.loads(v)) for k, v in _답('가나다 é 😀').items()}),
    '#빈답': (200, _답('')),
    '#없음': (200, _답(None)),
    '#길이걸림': (200, _답('', ('max_tokens', 'length'))),
    '#잘린답': (200, _답('여기까지만', ('max_tokens', 'length'))),
    '#거절': (200, _답(None, ('refusal', 'content_filter'))),
    '#쓰다거절': (200, _답('쓰다가', ('refusal', 'refusal'))),
    '#까닭없음': (200, _답('답', (None, None))),
    '#큰수': (200, _답('괜찮다', seed=18446744073709551615, created=1e30)),
    '#긴답': (200, _답('가나다라' * 50000)),
    '#공백앞': (200, {k: '\n\n   ' + v + '\n' for k, v in _답('기다린 답').items()}),
    '#401': (401, '{"type": "error", "error": {"type": "authentication_error", "message": "invalid x-api-key"}}'),
    '#402': (402, '{"error": "Insufficient credits"}'),
    '#404': (404, '{"type": "error", "error": {"type": "not_found_error", "message": "model: 없는모델"}}'),
    '#429': (429, 'slow down'),
    '#500': (500, ''),
    '#529': (529, '{"type": "error", "error": {"type": "overloaded_error", "message": "Overloaded"}}'),
    '#302': (302, ''),
    '#200오류': (200, '{"error": {"message": "모델이 바쁩니다", "code": 502}}'),
    '#글아님': (200, '<html>이건 JSON 이 아니다</html>'),
    '#답없음': (200, '{"choices": [], "content": {}}'),
    '#꼴다름': (200, '{"choices": [{"text": "옛 형식"}], "content": ["글", 3, {"type": "text"}, {"type": "text", "text": 5}]}'),
    '#목록': (200, '[1, 2]'),
}
_표시마다 = '반복 표 를 [%s] 에서 {\n    시도 {\n        답 = 질문("물음 " + 표)\n        만약 길이(답) > 1000 { 답 = "길이 " + 길이(답) + 답[-5:] }\n        출력(표, 답)\n    } 잡기(오류) { 출력(표, "잡힘: " + 오류) }\n}' % (
    ', '.join('"%s"' % k for k in AI_REPLIES))
AI_PROGRAMS = [
    _표시마다,
    '출력(질문("따옴표 \\" 역빗금 \\\\ 줄\\n탭\\t 끝 😀 #보통"))',
    '출력(질문("#보통", 없음), 질문("#보통", ""), 질문(12.5))\n시도 { 출력(질문()) } 잡기(오류) { 출력(오류) }',
    '출력(모델())\n출력(질문("가"))\n모델("바꾼모델")\n출력(모델(), 질문("나"))\n모델("claude-시험")\n출력(모델(), 질문("다"), 질문("라", "바꾼모델"))\n'
    '모델("")\n출력(모델(), 질문("마"))\n모델(없음)\n출력(모델())',
    '출력(체계질문("너는 시인이다", "바다 #보통"))\n출력(체계질문("", "지시 없음"))\n출력(체계질문("하나만"))\n출력(체계질문("가", "나", "claude-3"))\n출력(체계질문("가", "나", "gpt-3"))',
    '출력(분류("좋아요 #보통", ["긍정", "부정", 3]))\n출력(분류("글"))\n출력(분류("글", ["가"], "claude-3"))\n출력(분류("글", "가나", "gpt-3"))',
    '시도 { 출력(분류("글", 3)) } 잡기(오류) { 출력("잡힘") }',
    '출력(요약("긴 글 #보통"))\n출력(요약("긴 글", 5))\n출력(요약("긴 글", 1, "claude-3"))\n출력(요약("긴 글", 1, "gpt-3"))',
    '출력(번역("반갑습니다"))\n출력(번역("반갑습니다", "일본어"))\n출력(번역("반갑습니다", "일본어", "claude-3"))\n출력(번역("반갑습니다", "일본어", "gpt-3"))',
    '출력(추출("전화는 010 #보통", "전화번호"))\n출력(추출("어떤 긴 텍스트"))\n출력(추출("글", "값", "claude-3"))\n출력(추출("글", "값", "gpt-3"))',
    '출력(길이(질문("가나다라 #보통 " * 60000)))',                       # 본문 1.2MB — 명령줄·파이프 크기를 넘는다
    '함수 묻기(글) { 반환 질문(글 + " #401") }\n시도 { 묻기("가") } 잡기(오류) { 출력(오류) }\n출력("계속")',
    '출력(질문("처리 안 한 오류 #401"))',
]
# 설정 파일·셸에서 특별한 글자들을 넣은 가짜 키. 회사마다 달라야 섞여 가는 것을 잡는다
클로드키, 지피티키 = 'sk-ant-"\\{}$HOME`x`', "sk-oai-'%s;&|<>*?"


class _모의서버(http.server.BaseHTTPRequestHandler):
    받음 = []
    탈 = []                         # 두 구현이 똑같이 틀려도 잡도록, 요청의 꼴을 여기서도 본다

    def do_POST(self):
        본문 = self.rfile.read(int(self.headers.get('Content-Length') or 0)).decode('utf-8')
        요청 = json.loads(본문)
        머리 = {k: self.headers.get(k) for k in ('x-api-key', 'anthropic-version', 'Authorization', 'Content-Type')}
        cls = type(self)
        cls.받음.append((self.path, 머리, 요청))
        길 = 클로드길 if self.path.endswith(클로드길) else 지피티길
        if 길 == 클로드길:
            옳음 = (self.path == '/claude' + 클로드길 and 머리['x-api-key'] == 클로드키 and 머리['Authorization'] is None
                  and 머리['anthropic-version'] == '2026-10-21' and 요청['max_tokens'] == 16000
                  and [m['role'] for m in 요청['messages']] == ['user'] and 요청['model'].startswith('claude'))
        else:
            옳음 = (self.path == '/gpt/v1' + 지피티길 and 머리['Authorization'] == 'Bearer ' + 지피티키 and 머리['x-api-key'] is None
                  and 머리['anthropic-version'] is None and 'system' not in 요청 and 'max_tokens' not in 요청
                  and [m['role'] for m in 요청['messages']] in (['user'], ['system', 'user']) and not 요청['model'].startswith('claude'))
        if not 옳음 or 머리['Content-Type'] != 'application/json':
            cls.탈.append((self.path, 머리, 요청))
        글 = 요청['messages'][-1]['content']
        # 뒤에 오는 표시가 더 구체적일 수 있다(#거절 / #쓰다거절) — 가장 긴 것을 고른다
        맞음 = max((k for k in AI_REPLIES if k in 글), key=len, default=None)
        상태, 답 = AI_REPLIES[맞음] if 맞음 else (200, _답('메아리: ' + 요청['model'] + '|' + 글[:40]))
        답 = (답[길] if isinstance(답, dict) else 답).encode('utf-8')
        self.send_response(상태)
        if 상태 == 302:
            self.send_header('Location', '/%EB%8B%A4%EB%A5%B8%EA%B3%B3')
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(답)))
        self.end_headers()
        self.wfile.write(답)

    def do_GET(self):               # 302 를 따라오면 여기로 온다 — 오면 안 된다
        type(self).탈.append(('GET', self.path))
        self.send_error(404)

    def log_message(self, *a):
        pass


def mode_ai(binary, verbose):
    서버 = http.server.ThreadingHTTPServer(('127.0.0.1', 0), _모의서버)
    threading.Thread(target=서버.serve_forever, daemon=True).start()
    뿌리 = 'http://127.0.0.1:%d' % 서버.server_address[1]
    주소들 = {'ANTHROPIC_BASE_URL': 뿌리 + '/claude/', 'OPENAI_BASE_URL': 뿌리 + '/gpt/v1'}      # 끝의 / 는 떼고 붙인다
    둘다 = {'ANTHROPIC_API_KEY': 클로드키, 'OPENAI_API_KEY': 지피티키}
    fails = []
    세기 = 0

    def 한번(명령, src, td, **env):
        path = os.path.join(td, 'ai.ㄱㄴㄷ')
        with open(path, 'w', encoding='utf-8') as f:
            f.write(src)
        환경 = dict(os.environ, GANADA_FORCE_INTERP='1', no_proxy='127.0.0.1', NO_PROXY='127.0.0.1', **주소들)
        환경.update(둘다)
        환경.update(env)
        환경 = {k: v for k, v in 환경.items() if v is not None}
        _모의서버.받음, _모의서버.탈 = [], []
        p = subprocess.run(명령 + ['실행', path], capture_output=True, timeout=60, cwd=td, env=환경, stdin=subprocess.DEVNULL)
        return p.returncode, p.stdout.decode('utf-8', 'replace'), p.stderr.decode('utf-8', 'replace'), _모의서버.받음, _모의서버.탈

    파이썬, 씨 = [sys.executable, PY_INTERP], [os.path.abspath(binary)]
    with tempfile.TemporaryDirectory() as td:
        # 진짜 curl 앞에 명령줄을 적어 두는 가짜를 둔다 — 인증 키가 명령줄(ps)에 드러나면 안 된다
        진짜 = shutil.which('curl')
        if not 진짜:
            서버.shutdown()
            print('[ai] 실패: curl 이 없다 — C 구현의 AI 호출에 필요하다')
            return 1
        os.mkdir(os.path.join(td, 'bin'))
        가짜 = os.path.join(td, 'bin', 'curl')
        with open(가짜, 'w', encoding='utf-8') as f:
            f.write('#!/bin/sh\nprintf "%%s\\n" "$@" >> "%s/명령줄"\nexec "%s" "$@"\n' % (td, 진짜))
        os.chmod(가짜, 0o755)
        길 = os.path.join(td, 'bin') + os.pathsep + os.environ.get('PATH', '')
        하나 = '출력(모델())\n시도 { 출력(질문("가"), 질문("나", "claude-1"), 질문("다", "gpt-1")) } 잡기(오류) { 출력(오류) }'
        경우 = [(src, env) for src in AI_PROGRAMS for env in ({}, {'ANTHROPIC_API_KEY': None})]
        경우 += [(하나, env) for env in (
            {'OPENAI_API_KEY': None}, {'ANTHROPIC_API_KEY': None, 'OPENAI_API_KEY': None}, {'ANTHROPIC_API_KEY': ' \n '},
            {'ANTHROPIC_API_KEY': ' ' + 클로드키 + '\n', 'OPENAI_API_KEY': '\t' + 지피티키 + ' '},
            {'ANTHROPIC_API_KEY': 'a\nheader: b'}, {'OPENAI_API_KEY': '가나다'}, {'ANTHROPIC_BASE_URL': 'file:///etc/passwd'},
            {'ANTHROPIC_BASE_URL': 'http://가나다/'}, {'OPENAI_BASE_URL': 'http://a b/'}, {'OPENAI_BASE_URL': 'http://'})]
        for src, env in 경우:
            세기 += 1
            py, c = 한번(파이썬, src, td, **env), 한번(씨, src, td, PATH=길, **env)
            if py != c or py[4]:
                fails.append((src, env, py, c))
        # 고르는 규칙은 값으로 못박는다 — 두 구현이 똑같이 바뀌어도 알아채게
        for env, 기대 in (({}, 'claude-opus-5-6'), ({'OPENAI_API_KEY': None}, 'claude-opus-5-6'),
                        ({'ANTHROPIC_API_KEY': None}, 'gpt-6-luna'), ({'ANTHROPIC_API_KEY': None, 'OPENAI_API_KEY': None}, 'claude-opus-5-6')):
            세기 += 1
            r = 한번(씨, '출력(모델())', td, **env)
            if r[1] != 기대 + '\n':
                fails.append(('기본 모델', env, 기대, r))
        # 문구는 구현마다 다르지만 둘 다 잡히는 오류여야 하는 것 — 연결 거절
        for 명령 in (파이썬, 씨):
            세기 += 1
            r = 한번(명령, '시도 { 질문("가") } 잡기(오류) { 출력(오류) }\n출력("계속")', td, ANTHROPIC_BASE_URL='http://127.0.0.1:1')
            if r[0] != 0 or not r[1].startswith('AI 호출 실패: ') or not r[1].endswith('\n계속\n'):
                fails.append(('연결 거절', {}, r, r))
        세기 += 1
        r = 한번(씨, '시도 { 질문("가") } 잡기(오류) { 출력(오류) }', td, PATH=os.path.join(td, '없는곳'))
        if 'curl 프로그램이 필요합니다' not in r[1]:
            fails.append(('curl 없음', {}, r, r))
        세기 += 1
        기록 = os.path.join(td, '명령줄')
        명령줄 = ''                 # curl 을 한 번도 안 불렀으면 파일이 없다 — 그것도 실패다
        if os.path.exists(기록):
            with open(기록, encoding='utf-8') as f:
                명령줄 = f.read()
        if 'sk-' in 명령줄 or '물음' in 명령줄 or '--data-binary' not in 명령줄:
            fails.append(('명령줄에 키나 물음이 드러났거나 curl 을 부르지 않았다', {}, 명령줄[:300], ''))
    서버.shutdown()
    print(f'[ai] {세기 - len(fails)}/{세기} 통과 (모의 서버 — 출력·종료코드·보낸 요청 비교)')
    for src, env, py, c in fails[:15]:
        print(f'  FAIL {src[:120]!r} {env}')
        print(f'    py: {str(py)[:700]}')
        print(f'    C : {str(c)[:700]}')
    return len(fails)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('mode', nargs='?', default='all', choices=['tests', 'examples', 'ai', 'all'])
    ap.add_argument('--bin', default=os.path.join(ROOT, 'ganada'))
    ap.add_argument('-v', '--verbose', action='store_true')
    a = ap.parse_args()
    if not os.path.exists(a.bin):
        sys.exit(f'바이너리 없음: {a.bin}  (make 먼저)')
    fails = 0
    if a.mode in ('tests', 'all'):
        fails += mode_tests(a.bin, a.verbose)
    if a.mode in ('examples', 'all'):
        fails += mode_examples(a.bin, a.verbose)
    if a.mode in ('ai', 'all'):
        fails += mode_ai(a.bin, a.verbose)
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
