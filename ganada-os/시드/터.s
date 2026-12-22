# 가나다 터 — 뼈와 낳기가 함께 쓰는 주소와 번호. 한쪽만 고치면 어긋나므로 여기에만 적는다.

# ---- ELF 한 채의 자리 ----
        .equ BASE,      0x400000        # 기계어(읽기·실행)
        .equ HDR,       176             # ELF 머리 64 + 프로그램 머리 56 × 2
        .equ BONES_VA,  BASE + HDR      # 뼈 — Makefile 의 -Ttext 와 같아야 한다
        .equ DATA,      0x800000        # 여기부터 빈 칸(읽기·쓰기)

# ---- 빈 칸 ----
        .equ NUMBUF,    DATA            # 수를 글로 바꾸는 자리
        .equ ONEBYTE,   DATA + 0x40     # 읽기·쓰기 한 바이트
        .equ ARGC,      DATA + 0x48
        .equ ARGV,      DATA + 0x50
        .equ HEAPCUR,   DATA + 0x58     # 열만들기가 다음에 쓸 집 주소
        .equ MSGBUF,    DATA + 0x100    # 오류 문구를 짓는 자리
        .equ SIGSTK,    DATA + 0x1000   # 신호 손의 더미
        .equ SIGSTKSZ,  0xE000
        .equ GUARD0,    DATA + 0xF000   # 울타리: 닿으면 멈춘다
        .equ VSTACK,    DATA + 0x10000  # 값 더미 8MB
        .equ GUARD1,    VSTACK + 0x800000
        .equ LOCALS,    GUARD1 + 0x1000 # 이름 칸: 막마다 32칸
        .equ DEPTH,     65536           # 두꺼운 부르기의 깊이
        .equ GUARD2,    LOCALS + DEPTH * 256
        .equ HEAP,      GUARD2 + 0x1000 # 집
        .equ HEAPSZ,    0x10000000      # 256MB. 건드린 만큼만 실제로 쓴다
        .equ DATASZ,    HEAP + HEAPSZ - DATA

# ---- 뼈 맨 앞의 표 ----
        .equ 표_출력수,   0
        .equ 표_실패,     8
        .equ 표_열만들기, 16
        .equ 표_인수열기, 24
        .equ 표_인수만들기, 32
        .equ 표_시작,     40            # 여기부터 셋은 낳기가 채운다
        .equ 표_줄표,     48
        .equ 표_줄표끝,   56
        .equ 표길이,      64            # 바로 뒤가 뼈의 _start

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
        .equ 까닭_집가득, 5
        .equ 까닭_집주소, 6
        .equ 까닭_깊이,   7
        .equ 까닭_읽기,   8
        .equ 까닭_쓰기,   9
        .equ 까닭_닫기,   10
        .equ 까닭_열아님, 11
        .equ 까닭_집밖,   12
