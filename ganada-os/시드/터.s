# 가나다 터 — 뼈와 낳기가 함께 쓰는 주소와 번호. 한쪽만 고치면 어긋나므로 여기에만 적는다.

# ---- ELF 한 채의 자리 ----
        .equ BASE,      0x400000        # 기계어와 원문의 글(읽기·실행)
        .equ HDR,       120             # ELF 머리 64 + 프로그램 머리 56
        .equ BONES_VA,  BASE + HDR      # 뼈 — Makefile 의 -Ttext 와 같아야 한다
        .equ DATA,      0x1000000       # 여기부터 빈 칸(읽기·쓰기). 뼈가 시작할 때 얻는다

# ---- 빈 칸 ----
        .equ NUMBUF,    DATA            # 수를 글로 바꾸는 자리
        .equ ONEBYTE,   DATA + 0x40     # 읽기·쓰기 한 바이트
        .equ ARGC,      DATA + 0x48
        .equ ARGV,      DATA + 0x50
        .equ 처음더미,  DATA + 0x58     # 기계 더미의 바닥. 치울 때 여기까지 훑는다
        .equ 부른곳,    DATA + 0x60     # 손을 부른 기계어 — 손 안에서 난 오류의 줄
        .equ 틈,        DATA + 0x68     # 글·열을 놓는 빈 틈 [틈, 틈끝)
        .equ 틈끝,      DATA + 0x70
        .equ 빈사슬,    DATA + 0x78     # 치워서 생긴 빈 덩이들
        .equ 꼭대기,    DATA + 0x80     # 한 번이라도 쓴 터의 끝. 0 = 터를 아직 안 얻었다
        .equ 한도,      DATA + 0x88     # 여기를 넘기 전에 치운다
        .equ 터끝,      DATA + 0x90
        .equ 더럼,      DATA + 0x98     # 이 위는 아무도 안 쓴 0 이다
        .equ 산것,      DATA + 0xA0     # 지난번 치운 뒤 남은 바이트
        .equ 셈글,      DATA + 0xA8     # 글자 자리를 센 글과 그 번호·바이트. 차례로 읽을 때 처음부터 안 센다
        .equ 셈번호,    DATA + 0xB0
        .equ 셈자리,    DATA + 0xB8
        .equ 들임쓴,    DATA + 0xC0     # 입력 칸에서 쓴 곳과 찬 곳
        .equ 들임찬,    DATA + 0xC8
        .equ 임시글,    DATA + 0xD0     # 수를 바꾼 글 [길이][스물네 바이트]
        .equ MSGBUF,    DATA + 0x100    # 오류 문구를 짓는 자리
        .equ 들임칸,    DATA + 0x1000   # 입력에서 읽어 둔 것
        .equ 들임크기,  0x1000
        .equ 길칸,      DATA + 0x2000   # 0 으로 끝나는 경로
        .equ SIGSTK,    DATA + 0x3000   # 신호 손의 더미
        .equ SIGSTKSZ,  0xC000
        .equ GUARD0,    DATA + 0xF000   # 울타리: 닿으면 멈춘다
        .equ VSTACK,    DATA + 0x10000  # 값 더미 8MB
        .equ GUARD1,    VSTACK + 0x800000
        .equ LOCALS,    GUARD1 + 0x1000 # 이름 칸: 막마다 32칸
        .equ DEPTH,     65536           # 두꺼운 부르기의 깊이
        .equ GUARD2,    LOCALS + DEPTH * 256
        .equ HEAP,      GUARD2 + 0x1000 # 집
        .equ HEAPSZ,    0x10000000      # 256MB. 건드린 만큼만 실제로 쓴다
        .equ DATASZ,    HEAP + HEAPSZ - DATA

# ---- 글과 열의 터 ---- 처음 하나를 만들 때 얻는다. 못 얻으면 반씩 줄여 본다
        .equ OBJ,       0x100001000
        .equ OBJSZ,     0x400000000     # 16GB. 건드린 만큼만 실제로 쓴다
        .equ OBJMIN,    0x1000000
        .equ BITS,      0x4000000000    # 16바이트마다 한 비트: 1 = 덩이의 처음
        .equ MARKS,     0x5000000000    # 살아 있는 열을 따라갈 때 쓰는 더미
        .equ 첫한도,    0x400000        # 4MB 를 쓸 때까지는 안 치운다

# ---- 뼈 맨 앞의 표 ----
        .equ 표_출력수,   0
        .equ 표_실패,     8
        .equ 표_열만들기, 16
        .equ 표_인수열기, 24
        .equ 표_인수만들기, 32
        .equ 표_시작,     40            # 여기부터 셋은 낳기가 채운다
        .equ 표_줄표,     48
        .equ 표_줄표끝,   56
        .equ 표_손,       64            # 숫자열의 43 이 부르는 손들. 차례가 곧 번호다
        .equ 손수,        27
        .equ 표길이,      64 + 8 * (손수 + 1)   # 바로 뒤가 뼈의 _start
# 손 하나 = 주소 | 인자 수 << 56 | 값이 있으면 1 << 60

# ---- 함정 ----
# 셈이 넘치면 "jo 함정주소" 로 뛴다. 그 주소에는 아무것도 없어서 CPU 가 신호를 내고,
# 뼈의 신호 손이 주소에서 줄과 까닭을 읽는다: TRAP + 줄 × 16 + 까닭.
# 뜨거운 길에는 안 뛰는 점프 하나뿐이다.
        .equ TRAP,      0x60000000
        .equ TRAPSZ,    0x10000000
        .equ 까닭_넘침,   1
        .equ 까닭_영,     2
        .equ 까닭_열번호, 3
        .equ 까닭_열크기, 4
        .equ 까닭_자리,   5
        .equ 까닭_집주소, 6
        .equ 까닭_깊이,   7
        .equ 까닭_읽기,   8
        .equ 까닭_쓰기,   9
        .equ 까닭_닫기,   10
        .equ 까닭_집밖,   11
# 여기부터는 손만 낸다 (함정 주소에는 네 비트뿐이다)
        .equ 까닭_글번호, 16
        .equ 까닭_수아님, 17
        .equ 까닭_글자값, 18
        .equ 까닭_입력끝, 19
