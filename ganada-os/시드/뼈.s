# 가나다 뼈 — 모든 낳은 ELF 안에 들어가는 손.
# 숫자 명령이 기계어가 된 뒤, 이 손이 출력·집·파일·글을 연다. 멈춘 까닭도 이 손이 알린다.
# C 없음. 시스템호출만.
#
# 낳은 기계어가 쥐고 있는 칸: r15=값 더미 r13=값 수 rbx=이름 칸 rbp=막 r10=다음 막 r9=얇은 인자.
# 여기 손들은 그 여섯을 건드리지 않는다. 나머지는 마음대로 쓴다.
# 손은 인자를 rdi rsi rdx 로 받고 rax 로 돌려준다.

        .intel_syntax noprefix
        .include "시드/터.s"
        .global _start

        .text
표:                                     # 차례는 터.s 의 표_* 와 같다
        .quad 출력수
        .quad 조용히끝
        .quad 열만들기
        .quad 인수열기
        .quad 인수만들기
시작곳: .quad 0
줄표곳: .quad 0                         # (기계어 주소 u32, 원문 줄 u32) 가 주소 차례로
줄표끝: .quad 0

# 숫자열의 43 이 번호로 부르는 손들. 차례를 바꾸면 바이트/형식.md 와 첫묶기도 함께 바꾼다
        .macro 손 이름, 인자, 값
        .quad \이름 + (\인자 << 56) + (\값 << 60)
        .endm
손표:   .quad 0
        손 글출력,     1, 0             # 1
        손 글글,       2, 1             # 2  글 + 글
        손 글수,       2, 1             # 3  글 + 수
        손 수글,       2, 1             # 4  수 + 글
        손 글같다,     2, 1             # 5
        손 글작다,     2, 1             # 6
        손 글크다,     2, 1             # 7
        손 글참,       1, 1             # 8
        손 글길이,     1, 1             # 9
        손 글읽기,     2, 1             # 10
        손 글자르기,   3, 1             # 11
        손 글찾기,     2, 1             # 12
        손 글로,       1, 1             # 13
        손 수로,       1, 1             # 14
        손 수인가,     1, 1             # 15
        손 글자값,     1, 1             # 16
        손 값글자,     1, 1             # 17
        손 입력,       1, 1             # 18
        손 다읽기,     1, 1             # 19
        손 글쓰기,     2, 0             # 20
        손 글열기,     1, 1             # 21
        손 글만들기,   1, 1             # 22
        손 채운수열,   2, 1             # 23
        손 채운글열,   2, 1             # 24
        손 바이트열,   1, 1             # 25
        손 바이트길이, 1, 1             # 26
        손 한글자,     2, 1             # 27
        손 글조각,     1, 1             # 28 빈칸으로 나누기
        손 글나누기,   2, 1             # 29
        손 글합치기,   2, 1             # 30
        손 채운열열,   3, 1             # 31
        손 바이트읽기, 1, 1             # 32
        손 글되풀이,   2, 1             # 33 글 * 수
        손 수되풀이,   2, 1             # 34 수 * 글
        손 열더하기,   2, 0             # 35
        손 열빼기,     1, 1             # 36 맨 끝
        손 열자리빼기, 2, 1             # 37
        손 열끼우기,   3, 0             # 38
        손 수열찾기,   2, 1             # 39
        손 글열찾기,   2, 1             # 40
        손 수열정렬,   1, 0             # 41
        손 글열정렬,   1, 0             # 42
        손 열뒤집기,   1, 0             # 43
        손 수열차례,   1, 1             # 44
        손 글열차례,   1, 1             # 45
        손 열자르기,   3, 1             # 46
        손 글잇대기,   2, 0             # 47  이름 += 글
        손 수잇대기,   2, 0             # 48  이름 += 수
        손 무작위수,   2, 1             # 49
        손 무작위하나, 1, 1             # 50
        손 열섞기,     1, 0             # 51
        손 소수되기,   1, 1             # 52 수 → 소수
        손 소수더하기, 2, 1             # 53 여기부터 다섯은 둘 다 소수다
        손 소수빼기,   2, 1             # 54
        손 소수곱하기, 2, 1             # 55
        손 소수나누기, 2, 1             # 56
        손 소수나머지, 2, 1             # 57
        손 왼수더하기, 2, 1             # 58 여기부터 다섯은 왼쪽이 수, 오른쪽이 소수다
        손 왼수빼기,   2, 1             # 59
        손 왼수곱하기, 2, 1             # 60
        손 왼수나누기, 2, 1             # 61
        손 왼수나머지, 2, 1             # 62
        손 왼수견줌,   2, 1             # 63 수와 소수: 크면 1 같으면 0 작으면 -1
        손 소수글,     1, 1             # 64 소수 → 글
        손 글소수,     2, 1             # 65 글 + 소수
        손 소수잇글,   2, 1             # 66 소수 + 글
        손 소수로,     1, 1             # 67 글 → 소수
        손 소수인가,   1, 1             # 68
        손 소수다듬기, 3, 1             # 69 소수를 그 자리까지: 0 버림 1 올림 2 반올림
        손 소수정수,   2, 1             # 70 소수 → 수
        손 열소수되기, 1, 1             # 71 수를 담은 열을 그 자리에서 소수를 담은 열로
        손 오늘,       0, 1             # 72
        손 지금,       0, 1             # 73
        손 요일,       1, 1             # 74
        손 날수,       2, 1             # 75
        손 날더하기,   2, 1             # 76
        손 날짜인가,   1, 1             # 77
        손 흐른초,     0, 1             # 78

_start:
        # 빈 칸을 얻는다. 건드린 쪽만 실제로 쓴다
        mov edi, DATA
        mov esi, DATASZ
        call 터얻기
        js 못얻음
        mov rax, [rsp]
        mov [ARGC], rax
        lea rax, [rsp + 8]
        mov [ARGV], rax
        mov [처음더미], rsp
        mov edi, 1                      # CLOCK_MONOTONIC — 흐른초 가 여기서부터 잰다
        mov esi, offset 시작때         # 아래에서 정한 이름이라 offset 을 붙여야 주소가 된다
        mov eax, 228
        syscall

        # 울타리: 값 더미가 넘치면 이웃 칸을 덮지 않고 여기서 멈춘다
        mov edi, GUARD0
        call 울타리
        mov edi, GUARD1
        call 울타리
        mov edi, GUARD2
        call 울타리

        # 신호 손은 제 더미에서 돈다 — 기계 더미가 넘친 것도 알려야 한다
        lea rdi, [rip + 신호더미]
        xor esi, esi
        mov eax, 131                    # sigaltstack
        syscall
        mov edi, 11                     # SIGSEGV
        lea rsi, [rip + 신호손]
        xor edx, edx
        mov r10d, 8
        mov eax, 13                     # rt_sigaction
        syscall

        mov r15d, VSTACK
        xor r13d, r13d
        mov ebx, LOCALS
        xor ebp, ebp
        mov r10d, 칸수
        jmp qword ptr [rip + 시작곳]

울타리:
        mov esi, 4096
        xor edx, edx                    # PROT_NONE
        mov eax, 10                     # mprotect
        syscall
        ret

# rdi = 자리, rsi = 크기 → 못 얻으면 음수(js). r8·r9·r10 을 버린다
터얻기:
        mov edx, 3                      # 읽기 | 쓰기
        mov r10d, 0x4032                # PRIVATE | FIXED | ANONYMOUS | NORESERVE
        mov r8, -1
        xor r9d, r9d
        mov eax, 9                      # mmap
        syscall
        test rax, rax
        ret

못얻음:
        lea rsi, [rip + 말못얻음 + 1]
        movzx edx, byte ptr [rip + 말못얻음]
        mov edi, 2
        mov eax, 1
        syscall
        jmp 조용히끝

        .balign 8
신호더미:                               # stack_t
        .quad SIGSTK, 0, SIGSTKSZ
신호손:                                 # SA_SIGINFO | SA_RESTORER | SA_ONSTACK
        .quad 함정, 0x0C000004, 함정, 0
빈글:   .quad 0                         # 길이가 0 인 글이자 열
        .byte 10
        .balign 8

# 손 안에서 오류가 나면 부른 기계어의 줄을 말해야 한다
        .macro 손머리
        mov r11, [rsp]
        mov [부른곳], r11
        .endm

# ======== 수 ========

# rdi = 글 → rsi = 첫 숫자, rcx = 남은 바이트, r8d = 1 이면 음수. 앞뒤 빈칸은 본체만체한다. 없으면 9 로
        .macro 수손질
        mov rcx, [rdi]
        lea rsi, [rdi + 8]
1:      test rcx, rcx                   # 앞 빈칸
        jz 9f
        cmp byte ptr [rsi], ' '
        ja 2f
        inc rsi
        dec rcx
        jmp 1b
2:      cmp byte ptr [rsi + rcx - 1], ' '       # 뒤 빈칸
        ja 3f
        dec rcx
        jmp 2b
3:      xor r8d, r8d                    # 1 = 음수
        cmp byte ptr [rsi], '-'
        jne 4f
        inc r8d
        jmp 5f
4:      cmp byte ptr [rsi], '+'
        jne 6f
5:      inc rsi
        dec rcx
        jz 9f
6:
        .endm

# rax 를 십진수로 찍고 줄을 바꾼다
출력수:
        손머리
        mov edi, NUMBUF + 32
        mov byte ptr [rdi], 10
        call 수적기
        mov rsi, rdi
        mov edx, NUMBUF + 33
        sub edx, edi
        mov edi, 1
        mov eax, 1
        syscall
        test rax, rax
        js 쓰기오류
        ret

# rax(부호 있음) 의 십진 글자를 rdi 바로 앞에 거꾸로 적는다. rdi = 첫 글자
수적기:
        mov rcx, rax
        test rax, rax
        jns 1f
        neg rax                         # -2^63 은 그대로다. 나눗셈이 부호 없이 읽으므로 맞다
1:      mov r8d, 10
2:      xor edx, edx
        div r8
        add dl, '0'
        dec rdi
        mov [rdi], dl
        test rax, rax
        jnz 2b
        test rcx, rcx
        jns 3f
        dec rdi
        mov byte ptr [rdi], '-'
3:      ret

# rax 의 십진 글자를 임시글에 적는다. 임시글은 옮겨 적기만 하고 돌려주지 않는다
임시수:
        mov edi, NUMBUF + 32
        call 수적기
        mov rsi, rdi
        mov ecx, NUMBUF + 32
        sub ecx, edi
        mov [임시글], rcx
        mov edi, 임시글 + 8
        rep movsb
        ret

# ======== 소수 ========
# 사람이 손으로 셈하듯 십진수 열여섯 자리로 셈한다. 그래서 0.1 + 0.2 는 꼭 0.3 이다. 더 긴 답은 반올림한다.
# 한 칸에 담는 꼴: 0 은 0. 아니면 크기 = 자리 << 54 | 몸, 음수면 그것을 뒤집은 것(neg).
#     몸    숫자 열여섯 개를 이은 수. 첫 숫자는 0 이 아니다: 10^15 <= 몸 < 10^16
#     자리  첫 숫자가 10 의 몇 제곱 자리인가 + 256. 1 부터 511 까지
# 같은 수를 담는 꼴은 하나뿐이고, 큰 수일수록 크기도 크다. 그래서 견주기·차례로 세우기·찾기·참거짓은 모두
# 정수의 것을 그대로 쓴다.
        .equ 자리영,    256
        .equ 몸처음,    1000000000000000
        .equ 몸끝,      10000000000000000

        .balign 8
십의표: .quad 1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000
        .quad 10000000000, 100000000000, 1000000000000, 10000000000000, 100000000000000
        .quad 1000000000000000, 10000000000000000, 100000000000000000, 1000000000000000000
        .quad 10000000000000000000

# 크기 → 몸, 자리
        .macro 벗김 몸, 자리
        mov \자리, \몸
        shr \자리, 54
        shl \몸, 10
        shr \몸, 10
        .endm
# 부호를 뗀다
        .macro 크기만 답, 값
        mov \답, \값
        neg \답
        cmovs \답, \값
        .endm

소수되기:
        손머리
        mov rax, rdi
# rax = 수 → rax = 소수. 열여섯 자리가 넘는 수는 반올림한다. rcx rdx r8 r11 만 쓴다
수를소수:
        test rax, rax
        jz 1f
        mov r8, rax
        크기만 rax, r8
        mov ecx, 자리영 + 15
# rax = 몸으로 삼을 수(0 이 아니다), ecx = 그 수가 열여섯 자리라면 그 자리, r8 = 부호 → rax = 소수
다듬어싸기:
        bsr rdx, rax                    # 자릿수를 어림한다: 비트 수 × log10(2)
        imul edx, edx, 1233
        shr edx, 12
        lea r11, [rip + 십의표]
        cmp rax, [r11 + rdx * 8 + 8]
        sbb edx, -2
        neg edx
        add edx, 16                     # 모자란 자리
        js 2f
        imul rax, [r11 + rdx * 8]
        sub ecx, edx
# rax = 몸, ecx = 자리, r8 = 부호
싸기:
        lea edx, [rcx - 1]
        cmp edx, 511
        jae 3f
        shl rcx, 54
        or rax, rcx
        mov rdx, rax
        neg rdx
        test r8, r8
        cmovs rax, rdx
1:      ret
2:      neg edx                         # 넘친 자리
        add ecx, edx
        mov r11, [r11 + rdx * 8]
        xor edx, edx
        div r11
# rax = 몫(10^15 이상 10^16 이하), rdx = 나머지, r11 = 나눈 수: 반이 되면 올린다
올려싸기:
        add rdx, rdx
        cmp rdx, r11
        sbb rax, -1
        mov rdx, 몸끝
        cmp rax, rdx
        jb 싸기
        mov rax, 몸처음
        inc ecx
        jmp 싸기
3:      xor eax, eax                    # 너무 작으면 0 이다
        test ecx, ecx
        jle 1b
        mov edi, 까닭_큰소수
        jmp 손오류
# rax = 열일곱 자리: 끝자리 하나를 떼며 반올림한다. 그 아래 버린 것은 보지 않아도 된다
한자리떼기:
        inc ecx
        xor edx, edx
        mov r11d, 10
        div r11
        jmp 올려싸기

소수빼기:
        neg rsi
소수더하기:
        손머리
더하기몸:
        test rdi, rdi
        jz 3f
        test rsi, rsi
        jz 4f
        mov r8, rdi                     # 큰 쪽의 부호를 따른다
        크기만 rax, rdi
        크기만 rdx, rsi
        mov r12, rdi
        xor r12, rsi                    # 음수 = 부호가 다르다
        cmp rax, rdx
        jae 1f
        xchg rax, rdx
        mov r8, rsi
        mov rdi, rsi
1:      mov r14, rdi                    # 큰 쪽 그대로
        mov rdi, rax
        벗김 rdi, rcx
        mov rax, rdx
        벗김 rax, rsi
        neg esi
        add esi, ecx                    # 자리가 얼마나 벌어졌나
        jz 5f
        cmp esi, 17
        ja 2f                           # 작은 쪽이 너무 작아 답에 안 보인다
        lea r11, [rip + 십의표]
        mov r11, [r11 + rsi * 8]
        xor edx, edx
        div r11                         # 큰 쪽의 자리에 맞춘다
        test r12, r12
        js 6f
        add rax, rdi
        mov r12, 몸끝
        cmp rax, r12
        jb 올려싸기
        jmp 한자리떼기
2:      mov rax, r14
        ret
3:      mov rax, rsi
        ret
4:      mov rax, rdi
        ret
5:      # 자리가 같다
        test r12, r12
        js 7f
        add rax, rdi
        jmp 다듬어싸기
7:      sub rdi, rax
        mov rax, rdi
        jnz 다듬어싸기
        ret
6:      # 뺀다. 아래에서 하나를 꾸어 온다
        sub rdi, rax
        mov rax, rdi
        test rdx, rdx
        jz 다듬어싸기
        dec rax
        neg rdx
        add rdx, r11
        mov rdi, 몸처음
        cmp rax, rdi
        jae 올려싸기
        # 맨 앞자리가 사라졌다. 한 자리를 더 낸다
        dec ecx
        lea rdi, [rax + rax * 4]
        lea rax, [rdx + rdx * 4]
        add rax, rax
        xor edx, edx
        div r11
        lea rax, [rax + rdi * 2]
        cmp esi, 1
        je 다듬어싸기                   # 하나 벌어졌으면 남은 것이 없다. 앞자리가 더 사라졌을 수 있다
        jmp 올려싸기

소수곱하기:
        손머리
곱하기몸:
        test rdi, rdi
        jz 영소수
        test rsi, rsi
        jz 영소수
        mov r8, rdi
        xor r8, rsi
        크기만 rax, rdi
        크기만 rdx, rsi
        벗김 rax, rcx
        벗김 rdx, rdi
        lea ecx, [rcx + rdi - 자리영]
        mul rdx
        mov r11, 몸처음
        div r11
        mov rdi, 몸끝
        cmp rax, rdi
        jb 올려싸기
        jmp 한자리떼기
영소수:
        xor eax, eax
        ret

소수나누기:
        손머리
나누기몸:
        test rsi, rsi
        jz 영나눔
        test rdi, rdi
        jz 영소수
        mov r8, rdi
        xor r8, rsi
        크기만 rax, rdi
        크기만 r11, rsi
        벗김 rax, rcx
        벗김 r11, rdi
        neg edi
        lea ecx, [rcx + rdi + 자리영]
        mov rdx, 몸처음
        cmp rax, r11
        jae 1f
        mov rdx, 몸끝
        dec ecx
1:      mul rdx
        div r11
        jmp 올려싸기
영나눔:
        mov edi, 까닭_영
        jmp 손오류

# 나머지는 반올림 없이 꼭 맞다. 부호는 왼쪽을 따른다. 수의 나머지와 같다
소수나머지:
        손머리
나머지몸:
        test rsi, rsi
        jz 영나눔
        mov r8, rdi
        크기만 rax, rdi
        크기만 r11, rsi
        cmp rax, r11
        jb 3f                           # 작으면 그대로 나머지다 (0 도)
        벗김 rax, rdi
        벗김 r11, r14
        mov ecx, r14d
        sub edi, r14d
        xor edx, edx
        div r11
        lea r12, [rip + 십의표]
1:      test edi, edi
        jz 2f
        mov esi, 19
        cmp edi, esi
        cmovb esi, edi
        sub edi, esi
        mov rax, rdx
        mul qword ptr [r12 + rsi * 8]
        div r11
        jmp 1b
2:      mov rax, rdx
        test rax, rax
        jnz 다듬어싸기
        ret
3:      mov rax, rdi
        ret

# 왼쪽이 수, 오른쪽이 소수일 때
        .macro 왼수손 이름, 몸
\이름:
        손머리
        mov rax, rdi
        call 수를소수
        mov rdi, rax
        jmp \몸
        .endm
왼수빼기:
        neg rsi
        왼수손 왼수더하기, 더하기몸
        왼수손 왼수곱하기, 곱하기몸
        왼수손 왼수나누기, 나누기몸
        왼수손 왼수나머지, 나머지몸
왼수견줌:
        mov rax, rdi
        call 수를소수
        cmp rax, rsi
        setg al
        setl cl
        sub al, cl
        movsx rax, al
        ret

# rdi = 소수 → MSGBUF 에 [길이][글자들]. 뒤에 남는 0 은 안 적고, 딱 떨어지면 점도 안 적는다: 87.5 · 3 · 0.001
# 옮겨 적기만 하고 돌려주지 않는다
소수적기:
        mov rax, rdi
        mov edi, MSGBUF + 8
        test rax, rax
        jnz 1f
        mov byte ptr [rdi], '0'
        inc edi
        jmp 8f
1:      jns 2f
        neg rax
        mov byte ptr [rdi], '-'
        inc edi
2:      벗김 rax, r12
        sub r12d, 자리영                # 첫 숫자의 자리
        # 열여섯 숫자를 NUMBUF 에
        mov ecx, 100000000
        xor edx, edx
        div rcx
        mov r14d, edx                   # 뒤의 여덟
        mov esi, NUMBUF + 8
        call 여덟적기
        mov eax, r14d
        mov esi, NUMBUF + 16
        call 여덟적기
        mov r11d, 16                    # 적을 숫자의 수
3:      cmp byte ptr [NUMBUF + r11 - 1], '0'
        jne 4f
        dec r11d
        jmp 3b
4:      mov esi, NUMBUF
        mov al, '0'
        test r12d, r12d
        jns 5f
        mov word ptr [rdi], '0' | '.' << 8
        add edi, 2
        mov ecx, r12d
        not ecx                         # -자리 - 1
        rep stosb
        mov ecx, r11d
        rep movsb
        jmp 8f
5:      inc r12d                        # 점 앞에 적을 숫자의 수
        mov ecx, r12d
        cmp ecx, r11d
        cmova ecx, r11d
        sub r12d, ecx
        sub r11d, ecx
        rep movsb
        mov ecx, r12d
        rep stosb
        test r11d, r11d
        jz 8f
        mov byte ptr [rdi], '.'
        inc edi
        mov ecx, r11d
        rep movsb
8:      sub edi, MSGBUF + 8
        mov [MSGBUF], rdi
        ret
# eax(10^8 미만) 의 여덟 숫자를 rsi 바로 앞에
여덟적기:
        mov ecx, 10
        lea r8d, [rsi - 8]
1:      xor edx, edx
        div ecx
        add dl, '0'
        dec esi
        mov [rsi], dl
        cmp esi, r8d
        ja 1b
        ret

소수글:
        손머리
        call 소수적기
        mov esi, MSGBUF + 8             # rdi 는 그 길이다
        jmp 글베낌
글소수:
        손머리
        push rdi
        mov rdi, rsi
        call 소수적기
        pop rdi
        mov esi, MSGBUF
        jmp 잇기
소수잇글:
        손머리
        push rsi
        call 소수적기
        pop rsi
        mov edi, MSGBUF
        jmp 잇기

소수로:
        손머리
        call 소수읽기
        cmp edx, 1
        jb 1f
        mov r12, rdi                    # 알림이 이 글을 보여 준다
        mov edi, 까닭_수아님
        je 손오류
        mov edi, 까닭_큰소수
        jmp 손오류
1:      ret
소수인가:
        call 소수읽기
        xor eax, eax
        test edx, edx
        sete al
        ret

# rdi = 글 → rax = 소수, edx = 0 됐다 · 1 수가 아니다 · 2 너무 크다. 점이 없어도 된다. 점 앞뒤에는 숫자가 있어야 한다
소수읽기:
        수손질
        cmp byte ptr [rsi], '.'
        je 9f
        neg r8
        push r8
        xor eax, eax                    # 몸
        xor r11d, r11d                  # 몸에 든 숫자의 수. 앞의 0 은 안 센다
        xor r12d, r12d                  # 1 = 점을 지났다
        xor r14d, r14d                  # 열일곱째 숫자가 5 이상이면 1
        mov rdx, -1                     # 첫 숫자의 자리
1:      movzx r8d, byte ptr [rsi]
        cmp r8d, '.'
        je 5f
        sub r8d, '0'
        cmp r8d, 9
        ja 8f
        test r11, r11
        jnz 2f
        test r8d, r8d
        jnz 2f
        sub rdx, r12                    # 첫 숫자를 아직 못 만났다. 점 뒤의 0 이면 자리가 내려간다
        jmp 4f
2:      test r12d, r12d
        jnz 3f
        inc rdx
3:      inc r11
        cmp r11, 17
        ja 4f
        je 6f
        lea rax, [rax + rax * 4]
        lea rax, [r8 + rax * 2]
        jmp 4f
6:      cmp r8d, 5
        setae r14b
4:      inc rsi
        dec rcx
        jnz 1b
        jmp 7f
5:      test r12d, r12d
        jnz 8f
        inc r12d
        inc rsi
        dec rcx
        jnz 1b
8:      pop r8
9:      mov edx, 1
        ret
7:      pop r8
        test rax, rax
        jz 3f
        mov ecx, 16
        sub rcx, r11
        jbe 1f
        lea r11, [rip + 십의표]
        imul rax, [r11 + rcx * 8]
1:      add rax, r14
        mov rcx, 몸끝
        cmp rax, rcx
        jb 2f
        mov rax, 몸처음
        inc rdx
2:      cmp rdx, 511 - 자리영
        jg 4f
        cmp rdx, 1 - 자리영
        jl 5f
        lea ecx, [rdx + 자리영]
        call 싸기
3:      xor edx, edx
        ret
4:      mov edx, 2
        ret
5:      xor eax, eax
        xor edx, edx
        ret

# rax = 몫, rdx = 나머지, r11 = 나눈 수, r12 = 0 버림 · 1 올림 · 2 반올림. 부호는 보지 않는다: 크기를 줄이거나 키운다
        .macro 맞추기
        cmp r12d, 1
        jb 77f
        ja 76f
        neg rdx                         # 남은 것이 있으면 올린다
        adc rax, 0
        jmp 77f
76:     add rdx, rdx
        cmp rdx, r11
        sbb rax, -1
77:
        .endm
# rdi = 소수, rsi = 점 아래 몇 자리까지(음수면 점 위), rdx = 0 버림 · 1 올림 · 2 반올림 → 소수
소수다듬기:
        손머리
        test rdi, rdi
        jz 영소수
        mov r8, rdi
        mov r12, rdx
        mov eax, 1000                   # 더 크거나 작아도 답은 같다
        cmp rsi, rax
        cmovg rsi, rax
        neg rax
        cmp rsi, rax
        cmovl rsi, rax
        크기만 rax, rdi
        벗김 rax, rcx
        mov edx, 자리영 + 15
        sub edx, ecx
        sub edx, esi                    # 버릴 숫자의 수
        jle 1f
        mov ecx, 17
        cmp edx, ecx
        cmova edx, ecx
        lea r11, [rip + 십의표]
        mov r11, [r11 + rdx * 8]
        xor edx, edx
        div r11
        맞추기
        test rax, rax
        jz 영소수
        mov ecx, 자리영 + 15
        sub ecx, esi
        jmp 다듬어싸기
1:      mov rax, rdi
        ret
# rdi = 소수, rsi = 0 버림 · 1 올림 · 2 반올림 → 수
소수정수:
        손머리
        test rdi, rdi
        jz 영소수
        mov r8, rdi
        mov r12, rsi
        크기만 rax, rdi
        벗김 rax, rcx
        lea r11, [rip + 십의표]
        mov edx, 자리영 + 15
        sub edx, ecx                    # 점 아래의 숫자
        jle 2f
        mov ecx, 17
        cmp edx, ecx
        cmova edx, ecx
        mov r11, [r11 + rdx * 8]
        xor edx, edx
        div r11
        맞추기
1:      mov rdx, rax
        neg rdx
        test r8, r8
        cmovs rax, rdx
        ret
2:      neg edx                         # 뒤에 붙일 0
        cmp edx, 3
        ja 4f
        imul rax, [r11 + rdx * 8]       # 10^19 보다 작으니 부호 없이는 담긴다
        test rax, rax                   # 꼭 2^63 인 소수는 없다. 열여섯 자리로는 못 적는다
        jns 1b
4:      mov edi, 까닭_넘침
        jmp 손오류

# rdi = 수를 담은 새 열 → 같은 열. 칸마다 소수로
열소수되기:
        mov r12, rdi
        mov rsi, [rdi]
        mov r14, [rsi]
1:      sub r14, 1
        jb 2f
        mov rax, [rsi + r14 * 8 + 8]
        call 수를소수
        mov [rsi + r14 * 8 + 8], rax
        jmp 1b
2:      mov rax, r12
        ret

# ======== 날짜와 시각 ========
# 날짜는 "2026-12-31" 같은 글이다. 그대로 찍히고, 글로 견주면 앞선 날이 작다. 셈할 때는 1970-01-01 부터 센
# 날 수로 바꾼다. 달력은 지금 쓰는 것(그레고리력)을 0001-01-01 부터 9999-12-31 까지 그대로 늘려 쓴다.
# 시각은 이 컴퓨터가 있는 곳의 것이다. 운영체제는 세계 표준시만 알려 주므로, 시간대 파일을 여기서 읽는다
        .equ 첫날,      -719162         # 0001-01-01
        .equ 끝날,      2932896         # 9999-12-31
        .equ 때읽음,    때칸
        .equ 때길이,    때칸 + 8        # 시간대 파일의 바이트. 0 = 파일이 없다
        .equ 때글,      때칸 + 16       # TZ 의 글. 파일이 없으면 이것이 규칙이다
        .equ 때끝,      때칸 + 24       # 읽고 있는 것의 끝
        .equ 때꼬리,    때칸 + 40
        .equ 때표준,    때칸 + 48       # 표준시가 UTC 보다 앞선 초
        .equ 때여름,    때칸 + 56       # 여름 시간
        .equ 때해,      때칸 + 64
        .equ 여름시작,  때칸 + 72
        .equ 시작때,    때칸 + 80       # 프로그램이 시작한 때 (초, 나노초)
        .equ 때잰,      때칸 + 96
        .equ 때수,      때칸 + 128      # 시간대 파일 머리의 셈 여섯
        .equ 때본,      때칸 + 256      # 시간대 파일
        .equ 때본크기,  때크기 - 256

# → rax = 1970년부터 센 초 (세계 표준시)
벽시계:
        .ifdef 가짜시계                 # 검사용: 셋째 파일에서 여덟 바이트씩 시각을 받는다
        mov edi, 3
        mov esi, 때잰
        mov edx, 8
        xor eax, eax
        syscall
        .else
        xor edi, edi                    # CLOCK_REALTIME
        mov esi, 때잰
        mov eax, 228                    # clock_gettime
        syscall
        .endif
        mov rax, [때잰]
        ret

# → rax = 이곳의 시각으로 1970년부터 센 초
지역시각:
        call 벽시계
        mov r12, rax
        call 때차
        add rax, r12
        ret

# rax = 초 → rax = 날 수, rdx = 그날의 초. 1970 앞이면 날 수가 음수다
날나눔:
        cqo
        mov ecx, 86400
        idiv rcx
        test rdx, rdx
        jns 1f
        dec rax
        add rdx, rcx
1:      ret

# ecx = 해, esi = 달 → eax = 그 달의 날 수. rdx r8 을 버린다
달날수:
        mov eax, 31
        mov r8d, 2640                   # 4·6·9·11월의 비트
        bt r8d, esi
        jnc 1f
        dec eax
        ret
1:      cmp esi, 2
        jne 3f
        mov eax, 28
        test ecx, 3
        jnz 3f
        mov eax, ecx
        xor edx, edx
        mov r8d, 100
        div r8d
        test edx, edx
        jnz 2f
        test eax, 3                     # 백으로 나누어지면 사백으로도 나누어져야 윤년
        jz 2f
        mov eax, 28
        ret
2:      mov eax, 29
3:      ret

# ecx = 해, esi = 달, edi = 날 → rax = 날 수. rcx rdx rsi r8 r11 을 버린다
일수:
        cmp esi, 2                      # 해를 3월부터 세면 윤날이 맨 끝에 온다
        ja 1f
        dec ecx
        add esi, 9
        jmp 2f
1:      sub esi, 3
2:      mov eax, ecx
        xor edx, edx
        mov r8d, 400
        div r8d                         # eax = 400년 묶음, edx = 그 안의 해
        imul r11, rax, 146097           # 400년은 146097일
        mov ecx, edx
        imul eax, esi, 153              # 3월부터 그 달 앞까지의 날 = (153 × 달 + 2) / 5
        add eax, 2
        xor edx, edx
        mov r8d, 5
        div r8d
        lea eax, [rax + rdi - 1]
        imul r8d, ecx, 365
        add eax, r8d
        mov r8d, ecx
        shr r8d, 2
        add r8d, eax
        mov eax, ecx
        xor edx, edx
        mov ecx, 100
        div ecx
        sub r8d, eax
        lea rax, [r11 + r8 - 719468]
        ret

# rax = 날 수(첫날~끝날) → ecx = 해, esi = 달, edi = 날. rax rdx r8 r11 을 버린다
날풀기:
        add rax, 719468
        xor edx, edx
        mov ecx, 146097
        div rcx                         # rax = 400년 묶음, rdx = 그 안의 날
        imul r8d, eax, 400
        mov r11d, edx
        mov eax, r11d
        xor edx, edx
        mov ecx, 1460
        div ecx
        mov esi, r11d
        sub esi, eax
        mov eax, r11d
        xor edx, edx
        mov ecx, 36524
        div ecx
        add esi, eax
        mov eax, r11d
        xor edx, edx
        mov ecx, 146096
        div ecx
        sub esi, eax
        mov eax, esi
        xor edx, edx
        mov ecx, 365
        div ecx                         # eax = 묶음 안의 해
        mov edi, eax
        add r8d, eax
        imul esi, edi, 365
        shr eax, 2
        add esi, eax
        mov eax, edi
        xor edx, edx
        mov ecx, 100
        div ecx
        sub esi, eax
        sub r11d, esi                   # 3월 1일부터 센 날
        imul eax, r11d, 5
        add eax, 2
        xor edx, edx
        mov ecx, 153
        div ecx
        mov esi, eax                    # 3월 = 0
        imul eax, esi, 153
        add eax, 2
        xor edx, edx
        mov ecx, 5
        div ecx
        mov edi, r11d
        sub edi, eax
        inc edi
        cmp esi, 10
        jae 1f
        add esi, 3
        jmp 2f
1:      sub esi, 9
2:      cmp esi, 2
        ja 3f
        inc r8d
3:      mov ecx, r8d
        ret

# rsi = 읽는 곳, rdi = 끝 → eax = 이어진 숫자의 값, edx = 숫자의 수(다섯까지만 센다). r8 을 버린다
날숫자:
        xor eax, eax
        xor edx, edx
1:      cmp rsi, rdi
        jae 2f
        movzx r8d, byte ptr [rsi]
        sub r8d, '0'
        cmp r8d, 9
        ja 2f
        imul eax, eax, 10
        add eax, r8d
        inc rsi
        inc edx
        cmp edx, 5
        jb 1b
2:      ret

# rdi = 글 → rax = 날 수, edx = 0 날짜다 · 1 아니다. "2026-12-31" 이나 "2027-3-1". 앞뒤 빈칸은 본체만체한다
# 해는 꼭 네 자리다. r12 는 남긴다
날짜읽기:
        mov rcx, [rdi]
        lea rsi, [rdi + 8]
1:      test rcx, rcx
        jz 9f
        cmp byte ptr [rsi], ' '
        ja 2f
        inc rsi
        dec rcx
        jmp 1b
2:      cmp byte ptr [rsi + rcx - 1], ' '
        ja 3f
        dec rcx
        jmp 2b
3:      lea rdi, [rsi + rcx]
        call 날숫자
        cmp edx, 4
        jne 9f
        test eax, eax
        jz 9f
        mov r14d, eax                   # 해
        cmp rsi, rdi
        jae 9f
        cmp byte ptr [rsi], '-'
        jne 9f
        inc rsi
        call 날숫자
        dec edx                         # 달은 한두 자리
        cmp edx, 1
        ja 9f
        mov r11d, eax
        dec eax
        cmp eax, 11
        ja 9f
        cmp rsi, rdi
        jae 9f
        cmp byte ptr [rsi], '-'
        jne 9f
        inc rsi
        call 날숫자
        dec edx
        cmp edx, 1
        ja 9f
        cmp rsi, rdi                    # 뒤에 더 있으면 날짜가 아니다
        jne 9f
        test eax, eax
        jz 9f
        mov edi, eax
        mov ecx, r14d
        mov esi, r11d
        call 달날수
        cmp edi, eax
        ja 9f
        call 일수
        xor edx, edx
        ret
9:      mov edx, 1
        ret

# rdi = 글 → rax = 날 수. 날짜가 아니면 그 글을 보이고 멈춘다
날짜여야:
        mov r12, rdi
        call 날짜읽기
        test edx, edx
        jnz 1f
        ret
1:      mov edi, 까닭_날짜아님
        jmp 손오류

# eax = 0..99 → 두 글자를 [rdi] 에. rdx r8 을 버린다
두자리:
        xor edx, edx
        mov r8d, 10
        div r8d
        add al, '0'
        mov [rdi], al
        add dl, '0'
        mov [rdi + 1], dl
        add rdi, 2
        ret

# rax = 날 수 → 새 글 "해-달-날"
날짜글:
        cmp rax, 첫날
        jl 먼날
        cmp rax, 끝날
        jg 먼날
        call 날풀기
        push rdi
        push rsi
        mov eax, ecx
        xor edx, edx
        mov ecx, 100
        div ecx
        push rdx
        mov edi, MSGBUF + 8
        call 두자리
        pop rax
        call 두자리
        mov byte ptr [rdi], '-'
        inc rdi
        pop rax
        call 두자리
        mov byte ptr [rdi], '-'
        inc rdi
        pop rax
        call 두자리
        mov esi, MSGBUF + 8
        mov edi, 10
        jmp 글베낌
먼날:
        mov edi, 까닭_먼날
        jmp 손오류

오늘:
        손머리
        call 지역시각
        call 날나눔
        jmp 날짜글

지금:
        손머리
        call 지역시각
        call 날나눔
        mov eax, edx
        xor edx, edx
        mov ecx, 3600
        div ecx
        push rdx
        mov edi, MSGBUF + 8
        call 두자리
        mov byte ptr [rdi], ':'
        inc rdi
        pop rax
        xor edx, edx
        mov ecx, 60
        div ecx
        push rdx
        call 두자리
        mov byte ptr [rdi], ':'
        inc rdi
        pop rax
        call 두자리
        mov esi, MSGBUF + 8
        mov edi, 8
        jmp 글베낌

# rdi = 날짜 → "월요일"
요일:
        손머리
        call 날짜여야
        add rax, 719468 + 3             # 0 = 일요일
        xor edx, edx
        mov ecx, 7
        div rcx
        imul edx, edx, 3                # 한글 한 글자는 세 바이트
        lea rsi, [rip + 요일글]
        add rsi, rdx
        mov edi, MSGBUF + 8
        mov ecx, 3
        rep movsb
        lea rsi, [rip + 요일끝]
        mov ecx, 6
        rep movsb
        mov esi, MSGBUF + 8
        mov edi, 9
        jmp 글베낌
요일글: .ascii "일월화수목금토"
요일끝: .ascii "요일"

# rdi = 부터, rsi = 까지 → 며칠 뒤인가
날수:
        손머리
        push rsi
        call 날짜여야
        pop rdi
        push rax
        call 날짜여야
        pop rcx
        sub rax, rcx                    # 까지 - 부터
        ret

# rdi = 날짜, rsi = 며칠 → 그만큼 뒤의 날짜. 음수면 앞이다
날더하기:
        손머리
        push rsi
        call 날짜여야
        pop rcx
        add rax, rcx
        jo 먼날
        jmp 날짜글

날짜인가:
        call 날짜읽기
        xor eax, eax
        test edx, edx
        sete al
        ret

# → rax = 프로그램이 시작한 뒤 흐른 초(소수). 시계를 고쳐도 뒤로 가지 않는 시계를 쓴다
흐른초:
        손머리
        mov edi, 1                      # CLOCK_MONOTONIC
        mov esi, 때잰
        mov eax, 228
        syscall
        mov rcx, [때잰]
        sub rcx, [시작때]
        imul rcx, rcx, 1000000
        mov rax, [때잰 + 8]
        sub rax, [시작때 + 8]
        mov r8d, 1000
        cqo
        idiv r8
        add rax, rcx                    # 마이크로초
        test rax, rax
        jz 1f
        mov ecx, 자리영 + 15 - 6
        xor r8d, r8d
        jmp 다듬어싸기
1:      ret

# ---- 시간대 ----
# TZ 가 있으면 그 이름의 파일, 없으면 /etc/localtime 을 처음 한 번만 읽는다
때읽기:
        cmp qword ptr [때읽음], 0
        jne 9f
        mov qword ptr [때읽음], 1
        mov rsi, [처음더미]
        mov rax, [rsi]
        lea rsi, [rsi + rax * 8 + 16]   # 인수 뒤의 0 다음이 환경이다
1:      mov rdx, [rsi]
        test rdx, rdx
        jz 5f
        add rsi, 8
        cmp byte ptr [rdx], 'T'
        jne 1b
        cmp byte ptr [rdx + 1], 'Z'
        jne 1b
        cmp byte ptr [rdx + 2], '='
        jne 1b
        add rdx, 3
        cmp byte ptr [rdx], ':'
        jne 2f
        inc rdx
2:      mov [때글], rdx
        cmp byte ptr [rdx], 0           # 빈 TZ 는 세계 표준시
        je 9f
        mov edi, 길칸
        cmp byte ptr [rdx], '/'
        je 3f
        lea rsi, [rip + 때자리]
        mov ecx, offset 때자리길이
        rep movsb
3:      mov rsi, rdx
        jmp 4f
5:      lea rsi, [rip + 곳시각]
        mov edi, 길칸
4:      cmp edi, 길칸 + 4095
        jae 6f
        lodsb
        stosb
        test al, al
        jnz 4b
6:      mov byte ptr [길칸 + 4095], 0
        mov edi, 길칸
        xor esi, esi
        xor edx, edx
        mov eax, 2                      # open
        syscall
        test rax, rax
        js 9f
        mov rdi, rax
        xor r14d, r14d
7:      lea rsi, [r14 + 때본]
        mov edx, 때본크기
        sub edx, r14d
        jz 8f
        xor eax, eax                    # read
        syscall
        test rax, rax
        jle 8f
        add r14, rax
        jmp 7b
8:      mov [때길이], r14
        mov eax, 3                      # close
        syscall
9:      ret
때자리: .ascii "/usr/share/zoneinfo/"
        .equ 때자리길이, . - 때자리
곳시각: .asciz "/etc/localtime"

# r14 = 시간대 파일의 머리. 셈 여섯을 [때수] 에 적는다. 이상하면 CF=1
머리읽기:
        lea rax, [r14 + 44]
        cmp rax, [때끝]
        ja 9f
        cmp dword ptr [r14], 0x66695A54 # "TZif"
        jne 9f
        xor ecx, ecx
1:      mov eax, [r14 + rcx * 4 + 20]
        bswap eax
        cmp eax, 0x10000
        jae 9f
        mov [때수 + rcx * 8], rax
        inc ecx
        cmp ecx, 6
        jb 1b
        clc
        ret
9:      stc
        ret

# r12 = 세계 표준시의 초 → rax = 그때 이곳이 앞선 초. 알 수 없으면 0
# 파일(TZif 판 2 이상): 머리 44 + 4바이트 시각의 몸, 다시 머리 44 + 8바이트 시각의 몸, 끝줄의 규칙.
# 앞의 몸은 건너뛴다. 판 1(1990년대의 꼴)은 읽지 않는다
때차:
        call 때읽기
        cmp qword ptr [때길이], 0
        jne 파일때
        mov r14, [때글]
        test r14, r14
        jz 영차
        mov rax, r14
1:      cmp byte ptr [rax], 0
        je 2f
        inc rax
        jmp 1b
2:      mov [때끝], rax
        jmp 글규칙
파일때:
        mov r14d, 때본
        mov rax, [때길이]
        add rax, r14
        mov [때끝], rax
        call 머리읽기
        jc 영차
        cmp byte ptr [r14 + 4], 0       # 판 번호
        je 영차
        imul rax, [때수 + 24], 5        # 앞의 몸을 건너뛴다
        imul rdx, [때수 + 32], 6
        add rax, rdx
        add rax, [때수 + 40]
        mov rdx, [때수 + 16]
        lea rax, [rax + rdx * 8]
        add rax, [때수 + 8]
        add rax, [때수]
        lea r14, [r14 + rax + 44]
        call 머리읽기
        jc 영차
        add r14, 44                     # 몸: 바뀐 시각들, 그때의 갈래 번호들, 갈래(6바이트)들, …
        imul rax, [때수 + 24], 9
        imul rdx, [때수 + 32], 6
        add rax, rdx
        add rax, [때수 + 40]
        imul rdx, [때수 + 16], 12
        add rax, rdx
        add rax, [때수 + 8]
        add rax, [때수]
        add rax, r14
        cmp rax, [때끝]
        ja 영차
        mov [때꼬리], rax
        xor ecx, ecx                    # 지금까지 지난 바뀜의 수
3:      cmp rcx, [때수 + 24]
        jae 5f
        mov rax, [r14 + rcx * 8]
        bswap rax
        cmp rax, r12
        jg 6f
        inc ecx
        jmp 3b
5:      # 적힌 바뀜이 다 지났다. 끝줄의 규칙이 있으면 그것이 맞다
        mov rax, [때꼬리]
        lea rdx, [rax + 2]
        cmp rdx, [때끝]
        ja 6f
        cmp byte ptr [rax], 10
        jne 6f
        cmp byte ptr [rax + 1], 10
        je 6f
        lea r14, [rax + 1]
        mov rdx, r14
51:     cmp rdx, [때끝]
        jae 52f
        cmp byte ptr [rdx], 10
        je 52f
        inc rdx
        jmp 51b
52:     mov [때끝], rdx
        jmp 글규칙
6:      mov rax, [때수 + 24]
        lea rax, [r14 + rax * 8]        # 갈래 번호들
        xor edx, edx                    # 첫 바뀜 앞은 0번 갈래
        test ecx, ecx
        jz 7f
        movzx edx, byte ptr [rax + rcx - 1]
7:      cmp rdx, [때수 + 32]
        jae 영차
        add rax, [때수 + 24]
        imul rdx, rdx, 6
        mov eax, [rax + rdx]
        bswap eax
        movsxd rax, eax
        ret
영차:
        xor eax, eax
        ret

# ---- 규칙 글 ----  "KST-9"  "EST5EDT,M3.2.0,M11.1.0"  "<+1030>-10:30<+11>-11,M10.1.0,M4.1.0"
# 적힌 수는 서쪽이 양수다. r14 = 읽는 곳, [때끝] = 끝
# al = 지금 바이트. 끝이면 0
볼글:
        xor eax, eax
        cmp r14, [때끝]
        jae 1f
        mov al, [r14]
1:      ret

# 시간대 이름을 넘긴다: 글자 셋 이상이나 <...>. 없으면 CF=1
이름넘기:
        call 볼글
        cmp al, '<'
        jne 3f
1:      inc r14
        call 볼글
        test al, al
        jz 9f
        cmp al, '>'
        jne 1b
        inc r14
        clc
        ret
3:      xor ecx, ecx
4:      call 볼글
        or al, 32
        sub al, 'a'
        cmp al, 25
        ja 5f
        inc r14
        inc ecx
        jmp 4b
5:      cmp ecx, 3
        jb 9f
        clc
        ret
9:      stc
        ret

# 숫자 하나에서 셋 → ecx. 없으면 CF=1
수넘기:
        xor ecx, ecx
        xor edx, edx
1:      call 볼글
        sub al, '0'
        cmp al, 9
        ja 2f
        movzx eax, al
        imul ecx, ecx, 10
        add ecx, eax
        inc r14
        inc edx
        cmp edx, 3
        jb 1b
2:      test edx, edx
        jz 9f
        clc
        ret
9:      stc
        ret

# [+-]시[:분[:초]] → rax = 초(적힌 부호 그대로). 잘못이면 CF=1. rcx rdx r8 r11 을 버린다
시분초:
        xor r8d, r8d
        call 볼글
        cmp al, '-'
        jne 1f
        inc r8d
        inc r14
        jmp 2f
1:      cmp al, '+'
        jne 2f
        inc r14
2:      call 수넘기
        jc 9f
        imul r11d, ecx, 3600
        call 볼글
        cmp al, ':'
        jne 4f
        inc r14
        call 수넘기
        jc 9f
        imul ecx, ecx, 60
        add r11d, ecx
        call 볼글
        cmp al, ':'
        jne 4f
        inc r14
        call 수넘기
        jc 9f
        add r11d, ecx
4:      mov eax, r11d
        test r8d, r8d
        jz 5f
        neg rax
5:      clc
        ret
9:      stc
        ret

# 바뀌는 날 하나(Mm.w.d · Jn · n)와 시각(/시, 없으면 2시) → rax = [때해] 의 그 순간(그곳 시각으로 센 초). 잘못이면 CF=1
규칙때:
        call 볼글
        cmp al, 'M'
        jne 3f
        inc r14
        call 수넘기                     # 달
        jc 9f
        lea eax, [rcx - 1]
        cmp eax, 11
        ja 9f
        push rcx
        call 볼글
        cmp al, '.'
        jne 8f
        inc r14
        call 수넘기                     # 몇째 주. 5 는 마지막
        jc 8f
        lea eax, [rcx - 1]
        cmp eax, 4
        ja 8f
        push rcx
        call 볼글
        cmp al, '.'
        jne 7f
        inc r14
        call 수넘기                     # 요일. 0 = 일요일
        jc 7f
        cmp ecx, 6
        ja 7f
        push rcx
        mov ecx, [때해]
        mov esi, [rsp + 16]
        mov edi, 1
        call 일수                       # 그 달 1일
        push rax
        add rax, 719468 + 3
        xor edx, edx
        mov ecx, 7
        div rcx                         # edx = 1일의 요일
        mov rax, [rsp + 8]              # 찾는 요일
        sub eax, edx
        add eax, 7
        xor edx, edx
        div ecx                         # ecx 는 아직 7. edx = 처음 그 요일까지
        mov rax, [rsp + 16]
        dec eax
        imul eax, eax, 7
        lea edi, [rax + rdx + 1]        # 그 달의 날
        mov ecx, [때해]
        mov esi, [rsp + 24]
        call 달날수
1:      cmp edi, eax
        jbe 2f
        sub edi, 7
        jmp 1b
2:      pop rax                         # 1일의 날 수
        lea rax, [rax + rdi - 1]
        add rsp, 24
        jmp 6f
7:      add rsp, 8
8:      add rsp, 8
9:      stc
        ret
3:      cmp al, 'J'
        jne 4f
        inc r14
        call 수넘기                     # 1..365, 윤날은 안 센다
        jc 9b
        lea eax, [rcx - 1]
        cmp eax, 364
        ja 9b
        push rcx
        mov ecx, [때해]
        mov esi, 2
        call 달날수
        mov rcx, [rsp]
        cmp eax, 29
        jne 31f
        cmp ecx, 60
        jb 31f
        inc ecx
31:     dec ecx
        mov [rsp], rcx
        jmp 5f
4:      call 수넘기                     # 0..365, 윤날도 센다
        jc 9b
        cmp ecx, 365
        ja 9b
        push rcx
5:      mov ecx, [때해]
        mov esi, 1
        mov edi, 1
        call 일수
        pop rcx
        add rax, rcx
6:      imul rax, rax, 86400
        push rax
        call 볼글
        cmp al, '/'
        mov eax, 7200
        jne 61f
        inc r14
        call 시분초
        jc 62f
61:     pop rcx
        add rax, rcx
        clc
        ret
62:     add rsp, 8
        stc
        ret

# r12 = 세계 표준시의 초, r14..[때끝] = 규칙 → rax = 앞선 초. 못 읽으면 0
글규칙:
        call 이름넘기
        jc 영차
        call 시분초
        jc 영차
        neg rax
        mov [때표준], rax
        call 이름넘기                   # 여름 시간의 이름이 없으면 늘 표준시
        jc 표준
        mov rax, [때표준]
        add rax, 3600
        mov [때여름], rax
        call 볼글
        cmp al, ','
        je 3f
        call 시분초
        jc 표준
        neg rax
        mov [때여름], rax
        call 볼글
        cmp al, ','
        jne 표준
3:      inc r14
        mov rax, [때표준]
        add rax, r12
        call 날나눔
        cmp rax, 첫날
        jl 표준
        cmp rax, 끝날
        jg 표준
        call 날풀기
        mov [때해], rcx
        call 규칙때
        jc 표준
        sub rax, [때표준]               # 여름이 시작하는 때는 표준시로 적혀 있다
        mov [여름시작], rax
        call 볼글
        cmp al, ','
        jne 표준
        inc r14
        call 규칙때
        jc 표준
        sub rax, [때여름]               # 끝나는 때는 여름 시간으로
        mov rdx, rax
        mov rax, [여름시작]
        cmp rax, rdx
        jge 4f
        cmp r12, rax                    # 북쪽: 시작과 끝 사이가 여름
        jl 표준
        cmp r12, rdx
        jge 표준
        jmp 5f
4:      cmp r12, rax                    # 남쪽: 여름이 해를 넘어간다
        jge 5f
        cmp r12, rdx
        jge 표준
5:      mov rax, [때여름]
        ret
표준:
        mov rax, [때표준]
        ret

# ======== 글과 열의 터 ========
# 글의 값은 [길이] 의 주소다. 바뀌지 않으므로 여럿이 함께 가리켜도 된다.
#     글    [길이 = 바이트 수][바이트들][\n]   끝의 줄바꿈은 한 번에 찍으려고 붙여 둔다. 길이에 안 든다
# 열의 값은 상자의 주소다. 상자에는 몸의 주소 하나만 들었다. 칸이 모자라면 더 큰 몸으로 옮기고 상자만
# 고친다. 그래서 같은 열을 가리키던 이름들에게 모두 함께 는다.
#     상자  [몸의 주소]
#     몸    [길이 = 칸 수][칸 × 8][남는 칸]    몇 칸까지 드는지는 덩이의 크기에서 안다. 남는 칸은 훑지 않는다
# 그 앞 8바이트가 덩이의 머리다: 크기(16의 배수) | 1 살아 있음 | 2 칸마다 살펴야 함 | 4 빈 덩이 | 8 상자.
# 원문에 적힌 글은 기계어 곁에 있다. 머리가 없고 치우지도 않는다.
#
# 자리가 모자라면 치운다: 이름 칸·값 더미·기계 더미에서 닿는 덩이만 남긴다. 어느 칸이 글이고
# 어느 칸이 수인지 모르므로, 덩이의 처음을 가리키는 값은 모두 글이나 열로 친다. 덩이를 옮기지 않으니
# 수를 잘못 보아도 조금 더 남을 뿐이다.

# 새 덩이. rdi = 알맹이 바이트(첫 칸은 빼고), esi = 0 글·수만 든 몸, 2 글이나 열이 든 몸, 8 상자
#   → rax = 첫 칸의 주소, edx = 1 이면 알맹이가 처음부터 0 이다
# 치우기가 일어날 수 있다. 살릴 글과 열은 부르는 쪽이 기계 더미에 올려 둔다
새것:
        mov rax, OBJSZ - 64
        cmp rdi, rax
        ja 자리오류
        add rdi, 31
        and rdi, -16
        .ifdef 늘비움                   # 검사용: 새 덩이마다 치운다
        push rsi
        cmp qword ptr [꼭대기], 0
        je 1f
        call 틈닫기
        call 치우기
1:      pop rsi
        .endif
2:      mov rax, [틈]
        lea rcx, [rax + rdi]
        cmp rcx, [틈끝]
        ja 4f
        mov [틈], rcx
        or rsi, rdi
        mov [rax], rsi
        mov r8, OBJ
        mov rdx, rax
        sub rdx, r8
        shr rdx, 4
        mov r8, BITS
        bts qword ptr [r8], rdx
        xor edx, edx
        cmp rax, [더럼]
        setae dl
        cmp rcx, [더럼]
        jbe 3f
        mov [더럼], rcx
3:      add rax, 8
        ret
4:      call 틈찾기
        jmp 2b

# rdi 바이트가 들어갈 틈을 마련한다. 못 하면 오류로 끝난다. rdi·rsi 를 지킨다
틈찾기:
        push rsi
        cmp qword ptr [꼭대기], 0
        jne 1f
        call 터잡기
1:      call 틈닫기
        call 사슬에서
        jnc 2f
        call 위로
        jnc 2f
        call 치우기
        call 사슬에서
        jnc 2f
        # 치워도 맞는 틈이 없다. 산 것의 반만큼은 더 쓴 뒤에 다시 치운다
        mov rax, [산것]
        shr rax, 1
        mov ecx, 첫한도
        cmp rax, rcx
        cmovb rax, rcx
        add rax, rdi
        and rax, -16
        add rax, [꼭대기]
        call 한도두기
        call 위로
        jc 자리오류
2:      pop rsi
        ret

# 한도 = rax. 터의 끝을 넘지 않는다
한도두기:
        cmp rax, [터끝]
        cmova rax, [터끝]
        mov [한도], rax
        ret

터잡기:
        push rdi
        push r9
        push r10
        mov r12, OBJSZ
1:      mov rdi, OBJ
        mov rsi, r12
        call 터얻기
        jns 2f
        shr r12, 1
        cmp r12, OBJMIN
        jae 1b
        jmp 자리오류
2:      mov rdi, BITS
        mov rsi, r12
        shr rsi, 7
        call 터얻기
        js 자리오류
        mov rdi, MARKS
        mov rsi, r12
        shr rsi, 2
        call 터얻기
        js 자리오류
        mov rax, OBJ
        mov [꼭대기], rax
        mov [더럼], rax
        add r12, rax
        mov [터끝], r12
        add rax, 첫한도
        call 한도두기
        pop r10
        pop r9
        pop rdi
        ret

# 쓰던 틈의 남은 자리를 빈 덩이로 적어 둔다. 치울 때 덩이를 차례로 밟으므로 빈 데가 있으면 안 된다
틈닫기:
        mov rax, [틈]
        mov rcx, [틈끝]
        sub rcx, rax
        jbe 2f
        or rcx, 4
        mov [rax], rcx
        add rax, 16
        cmp rax, [더럼]
        jbe 1f
        mov [더럼], rax
1:      xor eax, eax
        mov [틈], rax
        mov [틈끝], rax
2:      ret

# 치워서 생긴 빈 덩이 가운데 맨 앞의 맞는 것을 틈으로 삼는다. 없으면 CF=1
사슬에서:
        cmp rdi, [못찾은]               # 이만한 것은 없다고 이미 알면 다시 훑지 않는다
        jae 5f
        mov r8d, 빈사슬                 # 이 고리를 가리키는 자리
        cmp rdi, 256
        ja 6f
        # 작은 것: 안 맞는 틈을 버리고 지나간다. 다음에 치울 때 다시 모인다. 같은 틈을 두 번 안 본다
1:      mov rax, [r8]
        test rax, rax
        jz 3f
        lea rdx, [rax + 8]
        cmp rdx, [찾던곳]               # 큰 것을 찾던 데가 떼어 낼 것의 고리면 맨 앞으로 물린다
        jne 2f
        mov [찾던곳], r8
2:      mov rcx, [rax]
        and rcx, -16
        mov rdx, [rdx]
        mov [r8], rdx
        cmp rcx, rdi
        jb 1b
        jmp 4f
3:      mov [못찾은], rdi
5:      stc
        ret
        # 큰 것: 작은 틈은 작은 것들에게 남겨 두고 지나간다. 지난번보다 작지 않은 것을 찾으면 지난번에 찾은 데서
        # 이어 찾는다. 그 앞에는 맞는 것이 없다
6:      cmp rdi, [찾던것]
        jb 7f
        mov r8, [찾던곳]
7:      mov rax, [r8]
        test rax, rax
        jz 3b
        mov rcx, [rax]
        and rcx, -16
        cmp rcx, rdi
        jae 8f
        lea r8, [rax + 8]
        jmp 7b
8:      mov [찾던것], rdi
        mov [찾던곳], r8
        mov rdx, [rax + 8]
        mov [r8], rdx
4:      mov [틈], rax
        add rcx, rax
        mov [틈끝], rcx
        clc
        ret

# 한도 안에서 터를 위로 늘려 틈으로 삼는다. 넘으면 CF=1
위로:
        mov rax, [꼭대기]
        lea rcx, [rax + rdi]
        cmp rcx, [한도]
        ja 1f
        lea rdx, [rax + 0x10000]        # 적어도 64KB 씩
        cmp rcx, rdx
        cmovb rcx, rdx
        cmp rcx, [한도]
        cmova rcx, [한도]
        mov [틈], rax
        mov [틈끝], rcx
        mov [꼭대기], rcx
        clc
        ret
1:      stc
        ret

# 닿는 덩이만 남기고 빈 덩이를 사슬로 엮는다. 틈은 닫혀 있어야 한다. rdi 를 지킨다
치우기:
        push rdi
        push rbx
        push r9                         # 얇은 인자도 뿌리다: 기계 더미와 함께 훑는다
        mov qword ptr [못찾은], -1
        mov r12, BITS
        mov r14, OBJ + 8
        xor eax, eax
        mov r11, [꼭대기]
        sub r11, r14
        cmovb r11, rax                  # 터가 아직 비었다: 첫 덩이가 첫 한도보다 크면 여기로 온다
        mov r8, MARKS
        mov rsi, rsp
        mov rdi, [처음더미]
        call 훑기
        mov esi, VSTACK
        lea rdi, [VSTACK + r13 * 8]
        call 훑기
        mov esi, LOCALS
        lea rdi, [LOCALS + r10 * 8]
        call 훑기
        mov rbx, MARKS
1:      cmp r8, rbx
        je 2f
        sub r8, 8
        mov rsi, [r8]
        mov rdi, [rsi]
        lea rdi, [rsi + rdi * 8 + 8]
        add rsi, 8
        call 훑기
        jmp 1b

2:      # 치울 글의 셈칸은 잊는다: 그 자리에 다른 글이 온다
        mov r8d, 셈표
        mov ecx, 셈칸수
9:      mov rax, [r8]
        mov rdx, rax
        sub rdx, r14
        cmp rdx, r11
        jae 10f                         # 원문에 적힌 글이거나 빈 셈칸
        test byte ptr [rax - 8], 1
        jnz 10f
        mov qword ptr [r8], 0
10:     add r8d, 64
        dec ecx
        jnz 9b
        # 치울 글은 주인표에서도 지운다
        mov r8d, 주인표
        mov ecx, 주인수
11:     mov rax, [r8]
        test rax, rax
        jz 12f
        test byte ptr [rax - 8], 1
        jnz 12f
        mov qword ptr [r8], 0
12:     add r8d, 8
        dec ecx
        jnz 11b

        # 쓸기: 덩이를 차례로 밟는다. rdx = 이어진 빈 덩이의 처음
        lea rsi, [r14 - 8]
        mov rdi, [꼭대기]
        mov r8d, 빈사슬
        xor edx, edx
        xor ebx, ebx                    # 산 바이트
3:      cmp rsi, rdi
        jae 7f
        mov rax, [rsi]
        mov rcx, rax
        and rcx, -16
        test al, 1
        jz 5f
        dec rax
        mov [rsi], rax
        add rbx, rcx
        test rdx, rdx
        jz 4f
        call 맺기
4:      add rsi, rcx
        jmp 3b
5:      test rdx, rdx
        cmovz rdx, rsi
        test al, 4
        jnz 6f
        lea rax, [rsi + 8]
        sub rax, r14
        shr rax, 4
        btr qword ptr [r12], rax
6:      add rsi, rcx
        jmp 3b
7:      test rdx, rdx
        jz 8f
        call 맺기
8:      mov qword ptr [r8], 0
        mov qword ptr [찾던것], 0       # 사슬이 새것이다. 큰 것은 맨 앞에서부터 찾는다
        mov qword ptr [찾던곳], 빈사슬
        mov [산것], rbx
        # 산 것의 두 배까지는 안 치우고 쓴다
        lea rax, [rbx + rbx]
        mov ecx, 첫한도
        cmp rax, rcx
        cmovb rax, rcx
        lea rax, [rax + r14 - 8]
        cmp rax, [꼭대기]
        cmovb rax, [꼭대기]
        call 한도두기
        pop r9
        pop rbx
        pop rdi
        ret

# [rdx, rsi) 를 빈 덩이 하나로 맺어 사슬 끝에 단다
맺기:
        mov rax, rsi
        sub rax, rdx
        or rax, 4
        mov [rdx], rax
        mov [r8], rdx
        lea r8, [rdx + 8]
        xor edx, edx
        ret

# [rsi, rdi) 의 칸마다: 덩이의 처음을 가리키면 살린다. 상자면 그 몸도 살리고, 글이나 열이 든 몸이면
# 나중에 그 속을 훑는다
훑기:
        cmp rsi, rdi
        jae 3f
1:      mov rax, [rsi]
        add rsi, 8
        sub rax, r14
        cmp rax, r11
        jae 2f
        test al, 15
        jnz 2f
        mov rcx, rax
        shr rcx, 4
        bt qword ptr [r12], rcx
        jnc 2f
        add rax, r14
        mov rcx, [rax - 8]
        test cl, 1
        jnz 2f
        or rcx, 1
        mov [rax - 8], rcx
        test cl, 8
        jz 4f
        mov rax, [rax]                  # 상자의 몸. 몸 하나를 가리키는 상자는 하나뿐이다
        mov rcx, [rax - 8]
        test cl, 1
        jnz 2f
        or rcx, 1
        mov [rax - 8], rcx
4:      test cl, 2
        jz 2f
        cmp qword ptr [rax], 0
        je 2f
        mov [r8], rax
        add r8, 8
2:      cmp rsi, rdi
        jb 1b
3:      ret

# rdi 바이트짜리 새 글 → rax. 길이와 끝의 줄바꿈을 적었다. 알맹이는 부르는 쪽이 채운다
글새로:
        push rdi
        inc rdi
        xor esi, esi
        call 새것
        pop rdi
        mov [rax], rdi
        mov byte ptr [rax + rdi + 8], 10
        ret

# [rsi, rsi + rdi) 를 새 글로. 그 바이트가 든 글은 부르는 쪽이 더미에 올려 둔다
글베낌:
        push rsi
        call 글새로
        pop rsi
        mov rcx, [rax]
        lea rdi, [rax + 8]
        rep movsb
        ret

# ======== 글 ========
글출력:
        손머리
        lea rsi, [rdi + 8]
        mov rdx, [rdi]
        inc rdx
        mov edi, 1
        call 쓰기모두
        js 쓰기오류
        ret

글쓰기:
        손머리
        mov rdx, [rsi]
        add rsi, 8
        call 쓰기모두
        js 쓰기오류
        ret

# rdi 핸들에 rsi 부터 rdx 바이트. 못 쓰면 음수(js)
쓰기모두:
        test rdx, rdx
        jz 1f
        mov eax, 1
        syscall
        test rax, rax
        js 2f
        add rsi, rax
        sub rdx, rax
        jmp 쓰기모두
1:      xor eax, eax
2:      ret

# 잇기. 한쪽이 비었으면 다른 쪽을 그대로 준다
글글:
        손머리
        mov rax, rsi
        cmp qword ptr [rdi], 0
        je 1f
        mov rax, rdi
        cmp qword ptr [rsi], 0
        jne 잇기
1:      ret
글수:
        손머리
        push rdi
        mov rax, rsi
        call 임시수
        pop rdi
        mov esi, 임시글
        jmp 잇기
수글:
        손머리
        push rsi
        mov rax, rdi
        call 임시수
        pop rsi
        mov edi, 임시글
잇기:
        push rdi
        push rsi
        mov rdi, [rdi]
        add rdi, [rsi]
        call 글새로
        pop rdx
        pop rsi
        mov rcx, [rsi]
        add rsi, 8
        lea rdi, [rax + 8]
        rep movsb
        mov rcx, [rdx]
        lea rsi, [rdx + 8]
        rep movsb
        ret

# ---- 이름에 든 글 뒤에 잇기 ----
# 이름 += 을 되풀이할 때마다 옛 글을 새 글로 옮겨 적으면 길이의 제곱이 걸린다. 그런데 여기서 새로 지은 글은 그
# 이름만 가리킨다. 다른 데로 넘어가기 전까지는 그 자리에서 늘려도 볼 사람이 없다. 그런 글을 주인표에 적어 둔다.
# 이름을 다른 데로 넘기는 자리마다 낳은 기계어가 먼저 주인표에서 지운다(숫자열 46). 그 뒤에 이으면 새로 짓는다

# rdi = 이름 칸, rsi = 이을 글
글잇대기:
        손머리
        mov r11, [rsi]
        test r11, r11
        jz 1f
        mov rax, [rdi]
        cmp qword ptr [rax], 0
        jne 잇대기
        mov [rdi], rsi                  # 빈 글 뒤에 이으면 그 글 그대로다
1:      ret
# rdi = 이름 칸, rsi = 이을 수
수잇대기:
        손머리
        push rdi
        mov rax, rsi
        call 임시수
        pop rdi
        mov esi, 임시글
        mov r11, [rsi]
        mov rax, [rdi]
# rdi = 이름 칸, rax = 거기 든 글, rsi = 이을 글, r11 = 이을 바이트(0 이 아니다)
잇대기:
        mov r8, [rax]
        lea r12, [r8 + r11]             # 이은 뒤의 바이트
        mov ecx, edi
        sub ecx, LOCALS
        and ecx, 주인수 * 8 - 1
        lea rdx, [r12 + 1]              # 처음에는 꼭 맞게 짓는다. 한 번만 잇고 마는 글이 많다
        cmp [주인표 + rcx], rax
        jne 1f
        mov r14, [rax - 8]
        and r14, -16
        lea rdx, [r12 + 17]             # 머리 8 + 길이 8 + 줄바꿈 1
        cmp rdx, r14
        jbe 2f
        lea rdx, [r12 + r12 + 1]        # 또 잇는다. 다음부터는 제자리에 이을 만큼 넉넉히
1:      push rdi
        push rsi
        push rcx
        push r11
        push r12
        mov rdi, rdx
        xor esi, esi
        call 새것
        pop r12
        pop r11
        pop rcx
        pop rsi
        pop rdi
        mov [주인표 + rcx], rax
        mov r8, [rdi]                   # 옛 글. 누가 아직 볼지 모르므로 건드리지 않는다
        mov [rdi], rax
        mov [rax], r12
        lea rdi, [rax + 8]
        mov rdx, rsi
        mov rcx, [r8]
        lea rsi, [r8 + 8]
        rep movsb
        lea rsi, [rdx + 8]
        mov rcx, r11
        rep movsb
        mov byte ptr [rdi], 10
        ret

2:      # 제자리에. 글자를 세어 둔 셈칸이 있으면 늘어난 만큼 더한다. 앞쪽의 자리들은 그대로 맞다
        mov edx, eax
        shl edx, 2
        and edx, (셈칸수 - 1) << 6      # 셈칸 과 같은 자리
        cmp [셈표 + rdx], rax
        jne 4f
        cmp byte ptr [rsi + 8], -64
        jge 3f
        mov qword ptr [셈표 + rdx], 0   # 깨진 글: 앞 글자에 붙는 바이트로 시작한다. 다시 세게 한다
        jmp 4f
3:      push rax
        push rsi
        push rdx
        add rsi, 8
        mov rcx, r11
        call 글자세기
        pop rdx
        add [셈표 + rdx + 8], rax
        pop rsi
        pop rax
4:      mov [rax], r12
        lea rdi, [rax + r8 + 8]
        lea rcx, [r12 + 23]             # 여덟씩 적으면 일곱 바이트까지 넘칠 수 있다
        cmp rcx, r14
        ja 6f
        cmp r11, 64
        ja 6f
5:      mov rdx, [rsi + 8]
        mov [rdi], rdx
        add rsi, 8
        add rdi, 8
        sub r11, 8
        ja 5b
        mov byte ptr [rax + r12 + 8], 10
        ret
6:      add rsi, 8
        mov rcx, r11
        rep movsb
        mov byte ptr [rdi], 10
        ret

# 되풀이. 수가 0 이거나 음수면 빈 글이다
수되풀이:
        xchg rdi, rsi
글되풀이:
        손머리
        test rsi, rsi
        jle 1f
        mov rax, [rdi]
        test rax, rax
        jz 1f
        mul rsi
        jc 자리오류
        push rdi
        mov rdi, rax
        call 글새로
        pop rsi
        mov rcx, [rsi]
        mov rdx, [rax]                  # 아직 안 적은 바이트
        add rsi, 8
        lea rdi, [rax + 8]
2:      sub rdx, rcx
        rep movsb
        jz 3f
        lea rsi, [rax + 8]              # 여태 적은 만큼을 다시 베낀다: 갈 때마다 두 배
        mov rcx, rdi
        sub rcx, rsi
        cmp rcx, rdx
        cmova rcx, rdx
        jmp 2b
1:      lea rax, [rip + 빈글]
3:      ret

# 견줌은 바이트 차례다. UTF-8 이라 글자 번호 차례와 같다
글같다:
        xor eax, eax
        mov rcx, [rdi]
        cmp rcx, [rsi]
        jne 4f
        sub rcx, 8
        jb 2f
1:      mov rdx, [rdi + rcx + 8]        # 끝에서부터 여덟씩
        cmp rdx, [rsi + rcx + 8]
        jne 4f
        sub rcx, 8
        jae 1b
2:      add ecx, 8                      # 앞에 남은 0~7바이트. 알맹이 자리는 언제나 여덟 이상이다
        jz 3f
        mov rdx, [rdi + 8]
        xor rdx, [rsi + 8]
        shl ecx, 3
        neg ecx                         # 뒤쪽 바이트를 밀어 버린다. cl 은 아래 여섯 비트만 본다
        shl rdx, cl
        jnz 4f
3:      inc eax
4:      ret
글크다:
        xchg rdi, rsi
글작다:
        xchg rdi, rsi                   # rsi 가 왼쪽, rdi 가 오른쪽
        mov rdx, [rsi]
        mov r8, [rdi]
        mov rcx, rdx
        cmp r8, rdx
        cmovb rcx, r8
        add rsi, 8
        add rdi, 8
        xor eax, eax                    # 짧은 쪽이 비었으면 "같다" 로 남는다
        repe cmpsb
        jne 1f
        cmp rdx, r8                     # 앞이 같으면 짧은 것이 작다
1:      setb al
        ret

글참:
        xor eax, eax
        cmp qword ptr [rdi], 0
        setne al
        ret

바이트길이:
        mov rax, [rdi]
        ret

글길이:
        call 셈칸
        mov rax, [r8 + 8]
        ret

# rsi 부터 rcx 바이트에 든 글자 수 → rax. 글자의 둘째 바이트부터는 0x80~0xBF 다. 그런 바이트로
# 시작하는 깨진 글은 거기까지를 한 글자로 친다. rdi·r8·r11·r12·r14 를 지킨다
글자세기:
        xor eax, eax
        test rcx, rcx
        jz 4f
        cmp byte ptr [rsi], -64
        setl al
        xor edx, edx
        sub rcx, 16
        jb 2f
        call 셈벡터
        pxor xmm4, xmm4
1:      movdqu xmm0, [rsi]
        pcmpgtb xmm0, xmm1
        pand xmm0, xmm2
        psadbw xmm0, xmm3
        paddq xmm4, xmm0
        add rsi, 16
        sub rcx, 16
        jae 1b
        movq rdx, xmm4
        add rax, rdx
        psrldq xmm4, 8
        movq rdx, xmm4
        add rax, rdx
        xor edx, edx
2:      add rcx, 16
        jz 4f
3:      cmp byte ptr [rsi], -64
        setge dl
        add rax, rdx
        inc rsi
        dec rcx
        jnz 3b
4:      ret

# rdi = 글 → r8 = 그 글의 셈칸. 처음 보는 글이면 글자 수를 세어 적는다. rdi·rsi·r12 를 지킨다
셈칸:
        mov r8, rdi
        shr r8, 4
        and r8d, 셈칸수 - 1
        shl r8d, 6
        add r8, 셈표
        cmp [r8], rdi
        jne 1f
        ret
1:      push rsi
        lea rsi, [rdi + 8]
        mov rcx, [rdi]
        call 글자세기
        pop rsi
        mov [r8], rdi
        mov [r8 + 8], rax
        xor eax, eax
        mov [r8 + 16], rax
        mov [r8 + 24], rax
        mov [r8 + 32], rax
        mov [r8 + 40], rax
        mov [r8 + 48], rax
        ret

# rdi = 글, rsi = 글자 번호 → rax = 그 글자의 바이트 자리. 번호 = 글자 수면 글의 끝이다.
# 더 크거나 음수면 CF=1 이고 rdx = 글자 수. rdi·rsi·r12 를 지킨다.
# 모두 한 바이트 글자면 번호가 곧 자리다. 아니면 글마다 적어 둔 두 자리와 글의 처음과 끝 가운데 가장
# 가까운 데서 걷는다. 가까우면 그 자리를 옮기고, 멀면 오래 안 쓴 쪽에 적는다. 그래서 앞에서든 뒤에서든
# 양쪽에서든 차례로 읽으면 긴 글도 한 번에 한 걸음이다
글자리:
        call 셈칸
        mov rdx, [r8 + 8]
        cmp rsi, rdx
        ja 9f                           # 부호 없이: 음수도 걸린다
        cmp rdx, [rdi]
        je 8f
        lea r11, [r8 + 16]              # r11 = 가까운 쪽, rcx = 거기서 몇 걸음
        mov rcx, rsi
        sub rcx, [r11]
        mov rax, rcx
        neg rax
        cmovns rcx, rax
        mov r14, rsi
        sub r14, [r8 + 32]
        mov rax, r14
        neg rax
        cmovns r14, rax
        lea rax, [r8 + 32]
        cmp r14, rcx
        cmovb r11, rax
        cmovb rcx, r14
        mov rax, [r11 + 8]
        mov r14, rsi
        sub r14, [r11]                  # 음수면 뒤로 걷는다
        cmp rcx, 64
        jbe 1f
        lea r11, [r8 + 16]              # 멀다: 마지막에 적은 쪽이 아닌 쪽에 적는다
        cmp r11, [r8 + 48]
        jne 1f
        add r11, 16
1:      mov [r8 + 48], r11
        cmp rsi, rcx
        jae 2f
        xor eax, eax                    # 글의 처음이 더 가깝다
        mov rcx, rsi
        mov r14, rsi
2:      sub rdx, rsi
        cmp rdx, rcx
        jae 3f
        mov rax, [rdi]                  # 글의 끝이 더 가깝다
        mov rcx, rdx
        mov r14, -1
3:      test r14, r14
        js 5f
        # 앞으로 rcx 걸음. 멀면 열여섯 바이트씩, 그 안에서 시작하는 글자만큼 뺀다
        cmp rcx, 16
        jbe 4f
        call 셈벡터
11:     movdqu xmm0, [rdi + rax + 9]
        add rax, 16
        call 열여섯세기
        sub rcx, rdx
        cmp rcx, 16
        ja 11b
4:      jrcxz 7f
12:     inc rax                         # 끝에 붙은 줄바꿈이 울타리다
        cmp byte ptr [rdi + rax + 8], -64
        jl 12b
        dec rcx
        jnz 12b
        jmp 7f
5:      # 뒤로
        cmp rcx, 16
        jbe 6f
        call 셈벡터
13:     sub rax, 16
        movdqu xmm0, [rdi + rax + 8]
        call 열여섯세기
        sub rcx, rdx
        cmp rcx, 16
        ja 13b
6:      jrcxz 7f
14:     dec rax
        cmp byte ptr [rdi + rax + 8], -64
        jl 14b
        dec rcx
        jnz 14b
7:      mov [r11], rsi
        mov [r11 + 8], rax
        clc
        ret
8:      mov rax, rsi
        clc
        ret
9:      stc
        ret

# 글자의 처음을 열여섯 바이트씩 세는 데 쓰는 값. rdx 를 버린다
셈벡터:
        mov edx, 0xBFBFBFBF             # -65 보다 크면 글자의 처음이다
        movd xmm1, edx
        pshufd xmm1, xmm1, 0
        mov edx, 0x01010101
        movd xmm2, edx
        pshufd xmm2, xmm2, 0
        pxor xmm3, xmm3
        ret
# xmm0 의 열여섯 바이트 가운데 글자의 처음은 몇인가 → rdx
열여섯세기:
        pcmpgtb xmm0, xmm1
        pand xmm0, xmm2
        psadbw xmm0, xmm3
        movd edx, xmm0
        psrldq xmm0, 8
        movd r14d, xmm0
        add edx, r14d
        ret

글읽기:
        손머리
        call 글자리
        jc 글번호오류
        mov rdx, rsi
        cmp rax, [rdi]
        je 글번호오류                   # 번호 = 글자 수: 읽을 글자가 없다
        mov rsi, rax
# rdi = 글, rsi = 바이트 자리 → 거기서 시작하는 한 글자
한글자:
        손머리
        mov rax, rsi
1:      inc rax                         # 끝에 붙은 줄바꿈이 울타리다
        cmp byte ptr [rdi + rax + 8], -64
        jl 1b
        push rdi
        sub rax, rsi
        lea rsi, [rdi + rsi + 8]
        mov rdi, rax
        call 글베낌
        pop rcx
        ret

# rdi = 글, rsi = 시작, rdx = 끝. [시작, 끝)
글자르기:
        손머리
        push rdx
        call 글자리
        jc 글번호오류
        mov r12, rax                    # 시작의 바이트 자리
        mov rdx, rsi
        pop rsi
        cmp rsi, rdx
        jl 거꾸로오류
        call 글자리
        jc 글번호오류
        push rdi
        lea rsi, [rdi + r12 + 8]
        sub rax, r12
        mov rdi, rax
        call 글베낌
        pop rcx
        ret
# rdx = 시작, rsi = 끝
거꾸로오류:
        mov r12, rdx
        mov r13, rsi
        mov edi, 까닭_거꾸로
        jmp 손오류
# rsi = 번호, rdx = 글자 수
글번호오류:
        mov r12, rsi
        mov r13, rdx
        mov edi, 까닭_글번호
        jmp 손오류

# rdi 부터 rdx 바이트 안에서 글 rsi 를 찾는다 → rax = 처음 나오는 주소. 없으면 CF=1.
# 찾을 글은 비어 있지 않다. rsi·r11·r12 를 지킨다
말찾기:
        mov r8, [rsi]
        sub rdx, r8
        jb 4f
        add rdx, rdi                    # 마지막으로 맞춰 볼 자리
        movzx eax, byte ptr [rsi + 8]
1:      cmp [rdi], al
        je 3f
2:      inc rdi
        cmp rdi, rdx
        jbe 1b
        stc
        ret
3:      mov rcx, r8                     # 첫 바이트가 같다. 나머지는 끝에서부터 본다
5:      dec rcx
        jz 6f
        movzx r14d, byte ptr [rdi + rcx]
        cmp r14b, [rsi + rcx + 8]
        je 5b
        jmp 2b
6:      mov rax, rdi
        clc
4:      ret

# rdi = 글, rsi = 찾을 글 → 처음 나오는 글자 번호, 없으면 -1
글찾기:
        xor eax, eax
        cmp [rsi], rax                  # 빈 글은 어디서나 맨 앞에 있다
        je 1f
        push rdi
        mov rdx, [rdi]
        add rdi, 8
        call 말찾기
        pop rsi
        jc 2f
        add rsi, 8
        mov rcx, rax
        sub rcx, rsi
        jmp 글자세기
2:      mov rax, -1
1:      ret

# 다음 조각. rdi = 글, rsi = 나눌 말(0 이면 빈칸들), rax = 볼 자리
#   → [rcx, rdx) = 조각, rax = 그다음에 볼 자리. 더 없으면 CF=1. rdi·rsi·r11 을 지킨다
다음조각:
        mov rdx, [rdi]
        test rsi, rsi
        jz 3f
        cmp qword ptr [rsi], 0
        je 2f
        cmp rax, rdx                    # 마지막 조각을 준 뒤의 자리는 끝 + 1 이다
        ja 9f
        push rax
        push rdi
        lea rdi, [rdi + rax + 8]
        sub rdx, rax
        call 말찾기
        pop rdi
        pop rcx
        jc 1f
        sub rax, rdi
        lea rdx, [rax - 8]
        mov rax, rdx
        add rax, [rsi]
        clc
        ret
1:      mov rdx, [rdi]
        lea rax, [rdx + 1]
        clc
        ret

2:      cmp rax, rdx                    # 나눌 말이 비었으면 글자마다
        jae 9f
        mov rcx, rax
        mov rdx, rax
7:      inc rdx
        cmp byte ptr [rdi + rdx + 8], -64
        jl 7b
        mov rax, rdx
        clc
        ret

3:      cmp rax, rdx                    # 빈칸들을 건너뛰고 빈칸이 아닌 만큼
        jae 9f
        cmp byte ptr [rdi + rax + 8], ' '
        ja 4f
        inc rax
        jmp 3b
4:      mov rcx, rax
5:      inc rax
        cmp rax, rdx
        jae 6f
        cmp byte ptr [rdi + rax + 8], ' '
        ja 5b
6:      mov rdx, rax
        clc
        ret
9:      stc
        ret

# rdi = 글 → 빈칸으로 나눈 조각들의 열. 이어진 빈칸은 하나로 치고 앞뒤 빈칸은 버린다
글조각:
        xor esi, esi
# rdi = 글, rsi = 나눌 말 → 조각들의 열
글나누기:
        손머리
        push rsi                        # [rsp+32] 나눌 말
        push rdi                        # [rsp+24] 글
        xor eax, eax
        xor r11d, r11d                  # 몇 조각인가
1:      call 다음조각
        jc 2f
        inc r11
        jmp 1b
2:      mov rdi, r11
        xor esi, esi
        mov edx, 2
        call 몸짓기
        push rax                        # [rsp+16] 몸
        push 0                          # [rsp+8] 몇째
        push 0                          # [rsp] 볼 자리
3:      mov rdi, [rsp + 24]
        mov rsi, [rsp + 32]
        mov rax, [rsp]
        call 다음조각
        jc 4f
        mov [rsp], rax
        lea rsi, [rdi + rcx + 8]
        mov rdi, rdx
        sub rdi, rcx
        call 글베낌
        mov rdx, [rsp + 16]
        mov rcx, [rsp + 8]
        mov [rdx + rcx * 8 + 8], rax
        inc qword ptr [rsp + 8]
        jmp 3b
4:      mov rax, [rsp + 16]
        add rsp, 40
        jmp 상자에

# rdi = 글을 담은 열, rsi = 사이에 넣을 말 → 모두 이은 글
글합치기:
        손머리
        mov rdi, [rdi]
        lea rax, [rip + 빈글]
        mov r8, [rdi]
        test r8, r8
        jz 4f
        push rdi
        push rsi
        lea rcx, [r8 - 1]
        imul rcx, [rsi]
        lea rdx, [rdi + 8]
1:      mov rax, [rdx]
        add rcx, [rax]
        add rdx, 8
        dec r8
        jnz 1b
        mov rdi, rcx
        call 글새로
        pop rdx
        pop r8
        lea rdi, [rax + 8]
        mov r11, [r8]
2:      add r8, 8
        mov rsi, [r8]
        mov rcx, [rsi]
        add rsi, 8
        rep movsb
        dec r11
        jz 4f
        mov rcx, [rdx]
        lea rsi, [rdx + 8]
        rep movsb
        jmp 2b
4:      ret

글로:
        손머리
        mov rax, rdi
        call 임시수
        mov esi, 임시글 + 8
        mov rdi, [임시글]
        jmp 글베낌

수로:
        손머리
        call 수읽기
        cmp edx, 1
        jb 1f
        mov r12, rdi                    # 알림이 이 글을 보여 준다
        mov edi, 까닭_수아님
        je 손오류
        mov edi, 까닭_넘침
        jmp 손오류
1:      ret
수인가:
        call 수읽기
        xor eax, eax
        test edx, edx
        sete al
        ret

# rdi = 글 → rax = 수, edx = 0 수다 · 1 수가 아니다 · 2 너무 크다. 앞뒤 빈칸은 본체만체한다
수읽기:
        수손질
        xor eax, eax
        mov edx, 1
6:      movzx r11d, byte ptr [rsi]      # 음수로 모은다: 가장 작은 수도 담긴다
        sub r11d, '0'
        cmp r11d, 9
        ja 9f
        cmp edx, 2
        je 7f
        imul rax, rax, 10
        jo 8f
        sub rax, r11
        jno 7f
8:      mov edx, 2
7:      inc rsi
        dec rcx
        jnz 6b
        cmp edx, 2
        je 10f
        test r8d, r8d
        jnz 11f
        neg rax
        jo 12f
11:     xor edx, edx
        ret
12:     mov edx, 2
10:     ret
9:      mov edx, 1
        ret

# 첫 글자의 번호(유니코드). UTF-8 이 아닌 바이트면 멈춘다
글자값:
        손머리
        mov rcx, [rdi]
        xor esi, esi
        xor edx, edx
        test rcx, rcx
        jz 글번호오류
        lea rsi, [rdi + 9]
        movzx eax, byte ptr [rdi + 8]
        cmp eax, 0x80
        jb 3f
        cmp eax, 0xC2
        jb 4f
        cmp eax, 0xF5
        jae 4f
        mov edx, 0x1F                   # 뒤에 한 바이트가 온다
        mov r8d, 1
        cmp eax, 0xE0
        jb 1f
        mov edx, 0x0F
        inc r8d
        cmp eax, 0xF0
        jb 1f
        mov edx, 0x07
        inc r8d
1:      and eax, edx
        cmp rcx, r8
        jbe 4f                          # 글이 글자 가운데서 끝난다
2:      movzx edx, byte ptr [rsi]
        xor edx, 0x80                   # 0x80~0xBF 라야 한다
        cmp edx, 0x40
        jae 4f
        shl eax, 6
        or eax, edx
        inc rsi
        dec r8d
        jnz 2b
3:      ret
4:      mov edi, 까닭_깨짐
        jmp 손오류

# 번호 → 그 글자 하나
값글자:
        손머리
        mov eax, 0x10FFFF
        cmp rdi, rax
        ja 1f
        mov eax, edi
        shr eax, 11
        cmp eax, 0x1B                   # 0xD800~0xDFFF 는 글자가 아니다
        je 1f
        mov eax, edi
        mov esi, 임시글 + 8
        mov ecx, 1
        cmp eax, 0x80
        jae 2f
        mov [rsi], al
        jmp 5f
1:      mov edi, 까닭_글자값
        jmp 손오류
2:      inc ecx
        mov edx, 0xC0
        cmp eax, 0x800
        jb 3f
        inc ecx
        mov edx, 0xE0
        cmp eax, 0x10000
        jb 3f
        inc ecx
        mov edx, 0xF0
3:      mov r8d, ecx                    # 뒤에서부터 여섯 비트씩
4:      dec r8d
        jz 6f
        mov edi, eax
        and edi, 0x3F
        or edi, 0x80
        mov [rsi + r8], dil
        shr eax, 6
        jmp 4b
6:      or eax, edx
        mov [rsi], al
5:      mov edi, ecx
        jmp 글베낌

# ======== 입력과 파일 ========

# rdi = 물을 말 → 한 줄. 줄바꿈은 뺀다
입력:
        손머리
        lea rsi, [rdi + 8]
        mov rdx, [rdi]
        mov edi, 1
        call 쓰기모두
        js 쓰기오류
        lea rax, [rip + 빈글]
        push rax                        # 여기까지 모은 것
1:      mov rsi, [들임쓴]
        mov rdx, [들임찬]
        sub rdx, rsi
        jnz 2f
        xor edi, edi
        mov esi, 들임칸
        mov edx, 들임크기
        xor eax, eax
        syscall
        test rax, rax
        js 읽기오류
        jz 4f
        mov qword ptr [들임쓴], 0
        mov [들임찬], rax
        jmp 1b
2:      lea rdi, [rsi + 들임칸]
        mov r8, rdi
        mov rcx, rdx
        mov al, 10
        repne scasb
        sete al
        movzx r12d, al                  # 1 = 줄이 끝났다
        sub rdi, r8
        add [들임쓴], rdi
        mov rdx, rdi
        sub rdx, r12
        mov rsi, r8
        pop rdi
        push r12
        call 이어붙임
        pop r12
        push rax
        test r12d, r12d
        jz 1b
        pop rax
        mov rcx, [rax]                  # 윈도 줄끝의 \r 도 뺀다
        test rcx, rcx
        jz 3f
        cmp byte ptr [rax + rcx + 7], 13
        jne 3f
        dec rcx
        mov [rax], rcx
        mov byte ptr [rax + rcx + 8], 10
3:      ret
4:      pop rax                         # 줄바꿈 없이 끝난 마지막 줄
        cmp qword ptr [rax], 0
        jne 3b
        mov edi, 까닭_입력끝
        jmp 손오류

# rdi = 글, rsi 부터 rdx 바이트(글·열의 터 밖) → 둘을 이은 새 글
이어붙임:
        push rdi
        push rsi
        push rdx
        mov rdi, [rdi]
        add rdi, rdx
        call 글새로
        pop rdx
        pop r8
        pop rsi
        mov rcx, [rsi]
        add rsi, 8
        lea rdi, [rax + 8]
        rep movsb
        mov rsi, r8
        mov rcx, rdx
        rep movsb
        ret

# rdi = 핸들 → 끝까지 읽은 글. 모은 만큼씩 크게 잡아 옮겨 적는 일을 줄인다
다읽기:
        손머리
        push rdi                        # [rsp+16] 핸들
        lea rax, [rip + 빈글]
        push rax                        # [rsp+8] 모은 글
        push 0                          # [rsp] 그 가운데 찬 바이트
        test rdi, rdi
        jnz 1f
        mov rsi, [들임쓴]               # 입력이 미리 읽어 둔 것부터
        mov rdx, [들임찬]
        sub rdx, rsi
        jz 1f
        lea rsi, [rsi + 들임칸]
        mov rdi, rax
        push rdx
        call 이어붙임
        pop rdx
        mov [rsp + 8], rax
        mov [rsp], rdx
        mov rax, [들임찬]
        mov [들임쓴], rax
1:      # 두 배(적어도 64KB)로 새로 잡고 앞을 옮긴다
        mov rdi, [rsp]
        add rdi, rdi
        mov eax, 0x10000
        cmp rdi, rax
        cmovb rdi, rax
        call 글새로
        mov rsi, [rsp + 8]
        add rsi, 8
        lea rdi, [rax + 8]
        mov rcx, [rsp]
        rep movsb
        mov [rsp + 8], rax
2:      mov rax, [rsp + 8]
        mov rdx, [rax]
        mov rcx, [rsp]
        sub rdx, rcx
        jz 1b                           # 가득 찼다
        lea rsi, [rax + rcx + 8]
        mov rdi, [rsp + 16]
        xor eax, eax
        syscall
        test rax, rax
        js 읽기오류
        jz 3f
        add [rsp], rax
        jmp 2b
3:      pop rcx
        pop rax
        pop rdi
        mov [rax], rcx
        mov byte ptr [rax + rcx + 8], 10
        ret

# rdi = 핸들 → 한 바이트, 끝이면 -1. 입력이 미리 읽어 둔 것이 남았으면 그것부터다
바이트읽기:
        손머리
        test rdi, rdi
        jnz 1f
        mov rax, [들임쓴]
        cmp rax, [들임찬]
        jb 2f
1:      xor eax, eax
        mov esi, ONEBYTE
        mov edx, 1
        syscall
        test rax, rax
        js 읽기오류
        movzx ecx, byte ptr [ONEBYTE]
        dec rax
        or rax, rcx
        ret
2:      inc qword ptr [들임쓴]
        movzx eax, byte ptr [rax + 들임칸]
        ret

# rdi = 경로 글 → 핸들. 못 열면 음수
글열기:
        xor esi, esi
        xor edx, edx
        jmp 1f
글만들기:
        mov esi, 577
        mov edx, 420
1:      mov rcx, [rdi]
        cmp rcx, 4096
        jae 2f
        mov r8d, esi
        lea rsi, [rdi + 8]
        mov edi, 길칸
        rep movsb
        mov byte ptr [rdi], 0
        mov edi, 길칸
        mov esi, r8d
        jmp 열어
2:      mov rax, -36                    # 이름이 너무 길다
        ret

# rax = 몇째 인수 → rax = 핸들. 없는 인수나 못 여는 파일이면 음수
인수열기:
        xor esi, esi
        xor edx, edx
        jmp 1f
인수만들기:
        mov esi, 577                    # 쓰기 | 만들기 | 비우기
        mov edx, 420                    # 0644
1:      test rax, rax
        js 2f
        inc rax
        cmp rax, [ARGC]
        jae 2f
        mov rcx, [ARGV]
        mov rdi, [rcx + rax * 8]
열어:   mov eax, 2
        syscall
        ret
2:      mov rax, -1
        ret

# ======== 열 ========

# rax = 길이 → 0 으로 찬 열
열만들기:
        mov rdi, rax
        xor esi, esi
# rdi = 길이, rsi = 칸마다 넣을 수
채운수열:
        손머리
        xor edx, edx
        jmp 1f
# rsi = 칸마다 넣을 글
채운글열:
        손머리
        mov edx, 2
1:      call 몸짓기
# rax = 몸 → 그 몸을 담은 상자. 이것이 열의 값이다
상자에:
        push rax
        xor edi, edi
        mov esi, 8
        call 새것
        pop rcx
        mov [rax], rcx
        ret

# rdi = 길이, rsi = 칸마다 넣을 값, edx = 0 수 · 2 글이나 열 → 몸
몸짓기:
        test rdi, rdi
        js 2f
        mov rax, OBJSZ / 8
        cmp rdi, rax
        ja 자리오류
        push rdi
        push rsi
        shl rdi, 3
        mov esi, edx
        call 새것
        pop rsi
        pop rcx
        mov [rax], rcx
        test rsi, rsi                   # 0 을 넣을 자리가 이미 0 이면 건드리지 않는다
        setnz r8b
        xor dl, 1
        or dl, r8b
        jz 3f
        mov rdx, rax
        lea rdi, [rax + 8]
        mov rax, rsi
        rep stosq
        mov rax, rdx
3:      ret
2:      mov edi, 까닭_열크기
        jmp 손오류

# rdi = 열, rsi = 값. 맨 끝에 한 칸을 더한다
열더하기:
        손머리
        mov rax, [rdi]
        mov rcx, [rax]
        call 몇칸까지
        cmp rcx, rdx
        jae 2f
1:      mov [rax + rcx * 8 + 8], rsi
        inc rcx
        mov [rax], rcx
        ret
2:      push rsi
        call 몸넓히기
        pop rsi
        jmp 1b

# rax = 몸 → rdx = 드는 칸 수. 덩이의 크기에서 머리와 길이 칸을 뺀 것이다
몇칸까지:
        mov rdx, [rax - 8]
        shr rdx, 4                      # 크기는 16의 배수이고 아래 네 비트는 표시다
        lea rdx, [rdx + rdx - 2]
        ret

# rdi = 열 → 두 배 큰 몸으로 옮긴다. rax = 새 몸, rcx = 길이. rdi 를 지킨다
몸넓히기:
        push rdi
        mov rcx, [rdi]
        mov esi, [rcx - 8]
        and esi, 2
        mov rdi, [rcx]
        shl rdi, 4
        add rdi, 32                     # 적어도 네 칸
        call 새것
        pop rdx
        mov rsi, [rdx]                  # 옛 몸. 옮기지 않으므로 치웠어도 그 자리다
        mov rcx, [rsi]
        inc rcx                         # 길이까지
        mov rdi, rax
        rep movsq
        mov [rdx], rax
        mov rdi, rdx
        mov rcx, [rax]
        ret

# rdi = 열 → 맨 끝 칸을 떼어 준다
열빼기:
        손머리
        mov rdx, [rdi]
        mov rcx, [rdx]
        dec rcx
        js 1f
        mov rax, [rdx + rcx * 8 + 8]
        mov [rdx], rcx
        ret
1:      mov edi, 까닭_빈열
        jmp 손오류

# rdi = 열, rsi = 번호 → 그 칸을 떼어 주고 뒤의 칸들을 한 칸씩 당긴다
열자리빼기:
        손머리
        mov rdx, [rdi]
        mov rcx, [rdx]
        cmp rsi, rcx
        jae 열번호오류
        lea rdi, [rdx + rsi * 8 + 8]
        mov rax, [rdi]
        dec rcx
        mov [rdx], rcx
        sub rcx, rsi
        lea rsi, [rdi + 8]
        rep movsq
        ret

# rdi = 열, rsi = 번호, rdx = 값. 그 번호 앞에 끼운다. 번호 = 길이면 맨 끝에 더하는 것과 같다
열끼우기:
        손머리
        mov r11, rdx
        mov rax, [rdi]
        mov rcx, [rax]
        cmp rsi, rcx
        ja 열번호오류
        call 몇칸까지
        cmp rcx, rdx
        jb 1f
        push r11
        push rsi
        call 몸넓히기
        pop rsi
        pop r11
1:      lea rdx, [rcx + 1]
        mov [rax], rdx
        lea rdi, [rax + rcx * 8 + 8]    # 끝에서부터 한 칸씩 민다
        lea rdx, [rax + rsi * 8 + 8]
        sub rcx, rsi
        lea rsi, [rdi - 8]
        std
        rep movsq
        cld
        mov [rdx], r11
        ret

# rdi = 열, rsi = 시작, rdx = 끝 → [시작, 끝) 칸들을 베껴 담은 새 열. 칸에 든 열까지 베끼지는 않는다
열자르기:
        손머리
        mov r11, [rdi]
        mov rcx, [r11]
        cmp rsi, rcx
        ja 열번호오류
        xchg rsi, rdx
        cmp rsi, rdx
        jl 거꾸로오류
        cmp rsi, rcx
        ja 열번호오류
        sub rsi, rdx                    # 몇 칸
        push rdi
        push rdx
        push rsi
        lea rdi, [rsi * 8]
        mov esi, [r11 - 8]
        and esi, 2
        call 새것
        pop rcx
        pop rdx
        pop rsi
        mov rsi, [rsi]
        lea rsi, [rsi + rdx * 8 + 8]
        mov [rax], rcx
        lea rdi, [rax + 8]
        rep movsq
        jmp 상자에

# rdi = 열, rsi = 찾을 수 → 처음 나오는 번호, 없으면 -1
수열찾기:
        mov rdi, [rdi]
        mov rcx, [rdi]
        xor eax, eax
1:      cmp rax, rcx
        jae 2f
        cmp [rdi + rax * 8 + 8], rsi
        je 3f
        inc rax
        jmp 1b
2:      mov rax, -1
3:      ret

# rdi = 글을 담은 열, rsi = 찾을 글 → 처음 나오는 번호, 없으면 -1
글열찾기:
        mov r11, [rdi]
        mov r14, rsi
        xor r12d, r12d
1:      cmp r12, [r11]
        jae 2f
        mov rdi, [r11 + r12 * 8 + 8]
        mov rsi, r14
        call 글같다
        test eax, eax
        jnz 3f
        inc r12
        jmp 1b
2:      mov r12, -1
3:      mov rax, r12
        ret

# ---- 차례로 세우기 ----

# rdi = 수를 담은 열. 작은 수부터 세운다.
# 먼저 앞에서부터 한 칸씩 제자리에 끼운다. 짧은 열과 거의 다 선 열은 이것으로 끝난다. 긴 열에서 미는 칸이
# 많아지면 그만두고 바이트마다 나누어 담는다
수열정렬:
        손머리
        mov rsi, [rdi]
        mov rcx, [rsi]
        lea r12, [rcx + rcx]            # 이만큼까지는 민다
        mov eax, 짧은열 * 짧은열        # 짧으면 끝까지
        cmp rcx, 짧은열
        cmovbe r12, rax
        mov r8d, 1
1:      cmp r8, rcx
        jae 4f
        mov rax, [rsi + r8 * 8 + 8]
        mov rdx, r8
2:      mov r11, [rsi + rdx * 8]        # 바로 앞 칸
        cmp r11, rax
        jle 3f
        mov [rsi + rdx * 8 + 8], r11
        dec rdx
        jnz 2b
3:      mov [rsi + rdx * 8 + 8], rax
        add r12, rdx
        sub r12, r8
        lea r8, [r8 + 1]
        jns 1b

        push rdi
        mov esi, [rsi - 8]
        and esi, 2
        lea rdi, [rcx * 8]
        call 새것                       # 옮겨 담을 몸
        mov rdi, [rsp]
        mov r8, [rdi]
        mov r12, [r8]
        mov [rax], r12
        shl r12, 3
        add r8, 8
        lea r11, [rax + 8]
        push rbx
        mov esi, 8
        call 나누어담기
        pop rbx
        pop rdi
        sub r8, 8                       # 마지막에 담은 몸이 이 열의 몸이다
        mov [rdi], r8
4:      ret

# 여덟 바이트 수로 시작하는 칸들을 작은 것부터 세운다. 맨 아래 바이트부터 차례로, 그 바이트가 같은 것끼리 나누어
# 담는다. 같은 것끼리는 있던 차례 그대로이므로 여덟 번이면 어떤 수든 선다.
# r8 = 칸들, r12 = 모두 몇 바이트, r11 = 그만한 빈 자리, rsi = 칸의 크기: 8 부호 있는 수 · 16 짝(부호 없는 열쇠)
#   → r8 = 다 선 칸들. 두 자리 가운데 하나다. r12·rsi 말고는 rbx 까지 버린다
나누어담기:
        mov rdx, [r8]
        xor r14d, r14d                  # 첫 칸과 다른 칸이 있는 비트들. 모두 같은 바이트는 건너뛴다
        xor ecx, ecx
1:      mov rax, [r8 + rcx]
        xor rax, rdx
        or r14, rax
        add rcx, rsi
        cmp rcx, r12
        jb 1b
        xor ebx, ebx                    # 몇째 바이트
2:      test r14b, r14b
        jz 7f
        mov edi, 바이트셈
        xor eax, eax
        mov ecx, 256
        rep stosq
        lea rcx, [r8 + r12]
        mov rdx, r8
3:      movzx eax, byte ptr [rdx + rbx]
        inc qword ptr [바이트셈 + rax * 8]
        add rdx, rsi
        cmp rdx, rcx
        jb 3b
        # 몇 개인지를 어디부터 담을지로 바꾼다. 부호 있는 수의 맨 위 바이트는 0x80 이 가장 작다
        xor eax, eax
        lea edx, [rbx + rsi]
        cmp edx, 7 + 8
        sete al
        shl eax, 7
        mov rdi, r11
        mov ecx, 256
4:      mov rdx, [바이트셈 + rax * 8]
        mov [바이트셈 + rax * 8], rdi
        imul rdx, rsi
        add rdi, rdx
        inc al
        dec ecx
        jnz 4b
        lea rcx, [r8 + r12]
5:      movzx eax, byte ptr [r8 + rbx]
        mov rdi, [바이트셈 + rax * 8]
        mov rdx, [r8]
        mov [rdi], rdx
        cmp esi, 8
        je 6f
        mov rdx, [r8 + 8]
        mov [rdi + 8], rdx
6:      add rdi, rsi
        mov [바이트셈 + rax * 8], rdi
        add r8, rsi
        cmp r8, rcx
        jb 5b
        sub r8, r12
        xchg r8, r11
7:      inc ebx
        shr r14, 8
        jnz 2b
        ret

# rdi = 글을 담은 열. 가나다순으로 세운다
글열정렬:
        손머리
        mov edx, 2
        call 짝세우기
1:      dec rcx
        js 2f
        mov rax, [rsi + 8]
        mov [r8], rax
        add rsi, 16
        add r8, 8
        jmp 1b
2:      ret

# rdi = 열 → 작은 것부터 세면 몇 번 칸들인지, 그 번호들을 담은 새 열. 같은 것은 번호가 작은 쪽이 앞이다
수열차례:
        xor edx, edx
        jmp 1f
글열차례:
        mov edx, 1
1:      손머리
        push rdi
        push rdx
        mov rdi, [rdi]
        mov rdi, [rdi]
        push rdi
        shl rdi, 3
        xor esi, esi
        call 새것
        pop rcx
        mov [rax], rcx
        call 상자에
        pop rdx
        pop rdi
        push rax
        call 짝세우기
        pop rax
        mov rdi, [rax]
2:      dec rcx
        js 3f
        mov rdx, [rsi + 8]
        sub rdx, r8
        shr rdx, 3
        add rdi, 8
        mov [rdi], rdx
        add rsi, 16
        jmp 2b
3:      ret

# 칸마다 (열쇠, 딸린 것) 한 짝을 지어 열쇠의 차례로 세운다. 열쇠는 부호 없이 견주면 차례가 되는 여덟 바이트다.
# rdi = 열, edx = 0 수(딸린 것은 칸의 주소) · 1 글(칸의 주소) · 2 글(그 글)
#   → rsi = 선 짝들, rcx = 몇 짝, r8 = 열의 첫 칸
짝세우기:
        push rdx
        push rdi
        mov rdi, [rdi]
        mov rdi, [rdi]
        shl rdi, 5                      # 짝은 열여섯 바이트. 합칠 자리까지 두 벌
        xor esi, esi
        call 새것
        pop rdi
        pop rdx
        mov r8, [rdi]
        mov rcx, [r8]
        add r8, 8
        push rcx
        push r8
        push rbx
        push rbp
        push r9
        push r10
        push r13
        push r15
        mov [딸린것], edx
        mov rbp, rcx
        shl rbp, 4                      # 첫 벌에서 둘째 벌까지
        lea r12, [rax + 8]
        lea r13, [r12 + rbp]
        mov rdi, r12
1:      cmp rdi, r13
        jae 3f
        mov rax, [r8]
        cmp edx, 2
        je 2f
        btc rax, 63                     # 수는 부호를 뒤집으면 열쇠다. 글의 열쇠는 글세우기가 적는다
        mov [rdi], rax
        mov rax, r8
2:      mov [rdi + 8], rax
        add rdi, 16
        add r8, 8
        jmp 1b
3:      test edx, edx
        jnz 4f
        call 열쇠세우기
        jmp 5f
4:      xor edx, edx
        call 글세우기
5:      mov rsi, r13
        sub rsi, rbp
        pop r15
        pop r13
        pop r10
        pop r9
        pop rbp
        pop rbx
        pop r8
        pop rcx
        ret

# 짝들 [r12, r13) 을 딸린 글의 차례로 세운다. rdx = 모두 같다고 이미 아는 앞쪽 바이트 수. r13·rbp 를 지킨다.
# 열쇠는 그다음 일곱 바이트(모자라면 0)와 남은 길이(일곱을 넘으면 8)다. 열쇠가 같은데 남은 것이 있으면
# 그것들끼리 다음 일곱 바이트로 다시 세운다. 그래서 견줄 때마다 글을 찾아가지 않는다
글세우기:
        mov rdi, r12
1:      cmp rdi, r13
        jae 5f
        mov rsi, [rdi + 8]
        cmp dword ptr [딸린것], 2
        je 2f
        mov rsi, [rsi]
2:      mov rcx, [rsi]
        mov r8, rcx
        sub r8, rdx
        cmp r8, 8
        jb 3f
        mov rax, [rsi + rdx + 8]
        bswap rax
        mov r8d, 8
        jmp 4f
3:      mov rax, [rsi + rcx]            # 글의 맨 끝 여덟 바이트. 그보다 짧은 글이면 길이 칸의 0 이 섞인다
        bswap rax
        lea ecx, [r8 * 8]
        neg ecx
        shl rax, cl                     # 남은 것만 위로 민다
4:      mov al, r8b
        mov [rdi], rax
        add rdi, 16
        jmp 1b
5:      push rdx
        call 열쇠세우기
        pop rdx
6:      cmp r12, r13
        jae 10f
        mov rax, [r12]
        mov rdi, r12
7:      add rdi, 16
        cmp rdi, r13
        jae 8f
        cmp [rdi], rax
        je 7b
8:      # 열쇠가 같은 무리 [r12, rdi)
        cmp al, 8                       # 남은 것이 없으면 똑같은 글들이다
        jne 9f
        lea rcx, [r12 + 16]
        cmp rdi, rcx
        je 9f
        add rdx, 7
        cmp rdi, r13
        je 글세우기                     # 마지막 무리는 되부르지 않고 이어서 한다
        push rdx
        push r13
        push rdi
        mov r13, rdi
        call 글세우기
        pop rdi
        pop r13
        pop rdx
        sub rdx, 7
9:      mov r12, rdi
        jmp 6b
10:     ret

# 짝들 [r12, r13) 을 열쇠의 차례로 세운다. 열쇠가 같으면 있던 차례 그대로다. 많으면 나누어 담고, 적으면
# 이미 선 짧은 줄 둘을 합쳐 긴 줄로 만들기를 되풀이한다. r12·r13·rbp 만 지킨다
열쇠세우기:
        mov rsi, r12
1:      add rsi, 16                     # 벌써 차례대로면 할 일이 없다
        cmp rsi, r13
        jae 9f
        mov rax, [rsi]
        cmp rax, [rsi - 16]
        jae 1b
        lea r15, [r12 + rbp]            # 둘째 벌
        mov r9, r13
        sub r9, r12
        cmp r9, 나눌짝 * 16
        jb 10f
        push r12
        mov r8, r12
        mov r11, r15
        mov r12, r9
        mov esi, 16
        call 나누어담기
        mov rdx, r12
        pop r12
        mov r14, r8
        jmp 11f
10:     mov r14, r12                    # r14 에서 r15 로 합친다
        mov r8d, 16                     # 이미 선 줄의 길이
2:      xor edx, edx
        mov rbx, r15
3:      lea rsi, [r14 + rdx]            # 줄 [rsi, r10) 과 바로 뒤의 줄 [rdi, r11)
        add rdx, r8
        cmp rdx, r9
        cmova rdx, r9
        lea rdi, [r14 + rdx]
        mov r10, rdi
        add rdx, r8
        cmp rdx, r9
        cmova rdx, r9
        lea r11, [r14 + rdx]
        cmp rdi, r11
        jae 6f
        mov rax, [rdi]                  # 뒷줄의 처음이 앞줄의 끝보다 작지 않으면 그대로 이으면 된다
        cmp rax, [rdi - 16]
        jb 4f
        mov r10, r11
        jmp 6f
4:      mov rax, [rdi]                  # 작은 쪽을 옮긴다. 어느 쪽일지 짐작할 수 없으므로 점프하지 않는다
        mov rcx, rsi
        cmp rax, [rsi]
        cmovb rcx, rdi
        movaps xmm0, [rcx]
        movaps [rbx], xmm0
        setb cl
        movzx ecx, cl
        shl ecx, 4
        add rdi, rcx
        xor ecx, 16
        add rsi, rcx
        add rbx, 16
        cmp rsi, r10
        jae 5f
        cmp rdi, r11
        jb 4b
        jmp 6f
5:      mov rsi, rdi                    # 한 줄이 끝났다. 남은 줄은 그대로 옮긴다
        mov r10, r11
6:      cmp rsi, r10
        jae 7f
        movaps xmm0, [rsi]
        movaps [rbx], xmm0
        add rsi, 16
        add rbx, 16
        jmp 6b
7:      cmp rdx, r9
        jb 3b
        xchg r14, r15
        add r8, r8
        cmp r8, r9
        jb 2b
11:     cmp r14, r12
        je 9f
8:      movaps xmm0, [r14 + rdx - 16]   # 둘째 벌에서 끝났으면 제자리로 옮긴다
        movaps [r12 + rdx - 16], xmm0
        sub rdx, 16
        jnz 8b
9:      ret

# rdi = 열. 앞뒤를 뒤집는다
열뒤집기:
        mov rsi, [rdi]
        mov rcx, [rsi]
        lea rdi, [rsi + rcx * 8]        # 맨 끝 칸
        add rsi, 8
1:      cmp rsi, rdi
        jae 2f
        mov rax, [rsi]
        mov rdx, [rdi]
        mov [rsi], rdx
        mov [rdi], rax
        add rsi, 8
        sub rdi, 8
        jmp 1b
2:      ret

# rsi = 번호, rcx = 길이
열번호오류:
        mov r12, rsi
        mov r13, rcx
        mov edi, 까닭_열번호
        jmp 손오류

# rdi = 길이, rsi = 열, rdx = 그 열이 몇 겹인가 → 칸마다 그 열을 따로 베껴 담은 열.
# 한 칸을 고쳐도 다른 칸은 그대로다
채운열열:
        손머리
        push rdx                        # [rsp+24] 겹
        push rsi                        # [rsp+16] 본
        xor esi, esi
        mov edx, 2
        call 몸짓기
        push rax                        # [rsp+8] 새 몸
        push 0                          # [rsp] 몇째
1:      mov rdx, [rsp + 8]
        mov rcx, [rsp]
        cmp rcx, [rdx]
        jae 2f
        mov rdi, [rsp + 16]
        mov rsi, [rsp + 24]
        call 열베낌
        mov rdx, [rsp + 8]
        mov rcx, [rsp]
        mov [rdx + rcx * 8 + 8], rax
        inc qword ptr [rsp]
        jmp 1b
2:      pop rcx
        pop rax
        add rsp, 16
        jmp 상자에

# rdi = 열, rsi = 몇 겹인가(1 = 수나 글을 담았다) → 속의 열까지 베낀 새 열
열베낌:
        mov rdi, [rdi]
        cmp rsi, 1
        ja 1f
        push rdi
        mov esi, [rdi - 8]
        and esi, 2
        mov rdi, [rdi]
        shl rdi, 3
        call 새것
        pop rsi
        mov rcx, [rsi]
        inc rcx                         # 길이까지
        mov rdi, rax
        rep movsq
        jmp 상자에
1:      push rsi                        # [rsp+24] 겹
        push rdi                        # [rsp+16] 본의 몸
        mov rdi, [rdi]
        xor esi, esi
        mov edx, 2
        call 몸짓기
        push rax                        # [rsp+8] 새 몸
        push 0                          # [rsp] 몇째
2:      mov rcx, [rsp]
        mov rdx, [rsp + 16]
        cmp rcx, [rdx]
        jae 3f
        mov rdi, [rdx + rcx * 8 + 8]
        mov rsi, [rsp + 24]
        dec rsi
        call 열베낌
        mov rdx, [rsp + 8]
        mov rcx, [rsp]
        mov [rdx + rcx * 8 + 8], rax
        inc qword ptr [rsp]
        jmp 2b
3:      pop rcx
        pop rax
        add rsp, 16
        jmp 상자에

# rdi = 글 → 바이트마다 한 칸인 열
바이트열:
        손머리
        push rdi
        mov rdi, [rdi]
        push rdi
        shl rdi, 3
        xor esi, esi
        call 새것
        pop rcx
        pop rsi
        mov [rax], rcx
        test rcx, rcx
        jz 상자에
        xor edx, edx
1:      movzx r8d, byte ptr [rsi + rdx + 8]
        mov [rax + rdx * 8 + 8], r8
        inc rdx
        cmp rdx, rcx
        jb 1b
        jmp 상자에

# ======== 무작위 ========

# → rax = 64비트. 어떤 값이든 똑같이 잘 나온다. 운영체제가 모은 것을 한 번에 4KB 씩 받아 두고 여덟 바이트씩 쓴다.
# rcx·rdx 를 버린다
무작위비트:
        mov rcx, [무작위남은]
        sub rcx, 8
        jb 1f
        mov [무작위남은], rcx
        mov rax, [무작위칸 + rcx]
        ret
1:      push rdi
        push rsi
        push r11
        mov edi, 무작위칸
        mov esi, 무작위크기
        xor edx, edx
        mov eax, 318                    # getrandom
        syscall
        pop r11
        pop rsi
        pop rdi
        and rax, -8                     # 덜 주면 준 만큼만 쓴다
        mov [무작위남은], rax
        jg 무작위비트
        mov edi, 까닭_무작위
        jmp 손오류

# rsi = 몇 가지(0 이면 2의 64제곱) → rax = 0 부터 그 앞까지에서 하나. rcx·rdx·r8 을 버린다
무작위번호:
        call 무작위비트
        test rsi, rsi
        jz 2f
        mul rsi                         # 위쪽 64비트가 번호다
        cmp rax, rsi
        jae 1f
        # 2의 64제곱이 몇 가지로 나누어떨어지지 않으면 어떤 번호는 한 번 더 나온다. 그 몫만큼은 버리고 다시 뽑는다
        mov r8, rax
        mov rcx, rdx
        mov rax, rsi
        neg rax
        xor edx, edx
        div rsi
        cmp r8, rdx
        mov rdx, rcx
        jb 무작위번호
1:      mov rax, rdx
2:      ret

# rdi = 작은 수, rsi = 큰 수 → 그 사이의 수 하나. 두 끝도 나온다
무작위수:
        손머리
        cmp rsi, rdi
        jl 1f
        sub rsi, rdi
        inc rsi
        call 무작위번호
        add rax, rdi
        ret
1:      mov r12, rdi
        mov r13, rsi
        mov edi, 까닭_뽑을범위
        jmp 손오류

# rdi = 열 → 든 것 하나. 열은 그대로다
무작위하나:
        손머리
        mov rdi, [rdi]
        mov rsi, [rdi]
        test rsi, rsi
        jz 1f
        call 무작위번호
        mov rax, [rdi + rax * 8 + 8]
        ret
1:      mov edi, 까닭_빈열
        jmp 손오류

# rdi = 열. 차례를 마구 바꾼다. 맨 끝 칸부터 하나씩, 그 칸까지에서 하나를 골라 맞바꾼다: 어떤 차례든 똑같이 잘 나온다
열섞기:
        손머리
        mov rdi, [rdi]
        mov r12, [rdi]
1:      cmp r12, 2
        jb 2f
        mov rsi, r12
        call 무작위번호
        mov rcx, [rdi + rax * 8 + 8]
        mov rdx, [rdi + r12 * 8]
        mov [rdi + rax * 8 + 8], rdx
        mov [rdi + r12 * 8], rcx
        dec r12
        jmp 1b
2:      ret

# ======== 멈춘 까닭 알리기 ========

자리오류:
        mov edi, 까닭_자리
        jmp 손오류
쓰기오류:
        mov edi, 까닭_쓰기
        jmp 손오류
읽기오류:
        mov edi, 까닭_읽기
# 손 안에서 난 오류: edi = 까닭, 부른곳 = 이 손을 부른 기계어. 글번호면 r12·r13 = 번호·길이
손오류:
        mov ebp, edi
        mov rax, [부른곳]
        dec rax                         # 부른 명령 안쪽 — 돌아갈 곳은 다음 줄일 수 있다
        call 줄구하기
        jmp 알림

# 신호 손: rdi=신호 rsi=siginfo rdx=ucontext
함정:
        mov r12, [rdx + 152]            # 멈출 때의 rcx (열 번호)
        mov r13, [rdx + 112]            # 멈출 때의 rsi (열 길이)
        mov rbx, [rdx + 160]            # 멈출 때의 rsp
        mov rcx, [rsi + 16]             # 건드린 주소
        mov rax, [rdx + 168]            # 멈출 때의 rip
        mov rdx, rax
        sub rdx, TRAP
        cmp rdx, TRAPSZ
        jae 1f
        # 낳기가 심은 함정: 주소가 곧 줄과 까닭이다
        mov ebp, edx
        and ebp, 15
        shr edx, 4
        mov r14d, edx
        jmp 알림
1:      # 뜻밖의 멈춤: 값 더미의 울타리나 기계 더미의 끝이면 너무 깊이 부른 것이다
        mov ebp, 까닭_깊이
        mov rdx, rcx
        sub rdx, GUARD1
        cmp rdx, 4096
        jb 2f
        mov rdx, rcx
        sub rdx, rbx
        add rdx, 0x10000
        cmp rdx, 0x20000
        jb 2f
        mov ebp, 까닭_집밖
2:      call 줄구하기
        test r14d, r14d
        jnz 알림
        # 뼈 안에서 멈췄다: 더미 위쪽에서 부른 기계어를 찾는다
        mov r8d, 16
3:      mov rax, [rbx]
        add rbx, 8
        call 줄구하기
        test r14d, r14d
        jnz 알림
        dec r8d
        jnz 3b

# ebp = 까닭, r14d = 줄(0 이면 모름), r12·r13 = 번호·길이
알림:
        mov edi, MSGBUF
        lea rsi, [rip + 말머리]
        call 붙임
        test r14d, r14d
        jz 1f
        lea rsi, [rip + 말여는]
        call 붙임
        mov eax, r14d
        call 붙수
        lea rsi, [rip + 말행]
        call 붙임
1:      lea rax, [rip + 까닭표]
        mov rsi, [rax + rbp * 8]
        call 붙임
        lea rsi, [rip + 말번호]
        lea r11, [rip + 말길이]
        cmp ebp, 까닭_열번호
        je 2f
        cmp ebp, 까닭_글번호
        je 2f
        lea rsi, [rip + 말시작]
        lea r11, [rip + 말끝]
        cmp ebp, 까닭_뽑을범위
        je 2f
        cmp ebp, 까닭_거꾸로
        jne 3f
2:      call 붙임
        mov rax, r12
        call 붙수
        mov rsi, r11
        call 붙임
        mov rax, r13
        call 붙수
3:      cmp ebp, 까닭_날짜아님
        je 31f
        cmp ebp, 까닭_수아님
        jne 7f
31:
        # 무슨 글이었는지 앞 60바이트까지 보인다. 줄바꿈 같은 것은 빈칸으로
        lea rsi, [rip + 말따옴]
        call 붙임
        lea r11, [rip + 말닫음]
        mov rcx, [r12]
        lea rsi, [r12 + 8]
        cmp rcx, 60
        jbe 5f
        lea r11, [rip + 말줄임]
        mov ecx, 60
4:      cmp byte ptr [rsi + rcx], -64   # 글자 가운데서 자르지 않는다
        jge 5f
        dec ecx
        jnz 4b
5:      jrcxz 6f
        lodsb
        mov ah, ' '
        cmp al, ' '
        jae 8f
        mov al, ah
8:      stosb
        dec ecx
        jmp 5b
6:      mov rsi, r11
        call 붙임
7:      mov byte ptr [rdi], 10
        inc edi
        mov edx, edi
        sub edx, MSGBUF
        mov esi, MSGBUF
        mov edi, 2
        mov eax, 1
        syscall
조용히끝:
        mov edi, 1
        mov eax, 60
        syscall

# rax = 기계어 주소 → r14d = 원문 줄. 낳은 기계어가 아니면 0
줄구하기:
        xor r14d, r14d
        cmp rax, [rip + 시작곳]
        jb 2f
        mov rdx, [rip + 줄표곳]
        cmp rax, rdx
        jae 2f
1:      cmp rdx, [rip + 줄표끝]
        jae 2f
        mov ecx, [rdx]
        cmp rcx, rax
        ja 2f
        mov r14d, [rdx + 4]
        add rdx, 8
        jmp 1b
2:      ret

# rsi = 길이 한 바이트 + 글 → rdi 에 잇는다
붙임:
        movzx ecx, byte ptr [rsi]
        inc rsi
        rep movsb
        ret

# rax 의 십진 글자를 rdi 에 잇는다
붙수:
        push rdi
        mov edi, NUMBUF + 32
        call 수적기
        mov rsi, rdi
        mov ecx, NUMBUF + 32
        sub ecx, edi
        pop rdi
        rep movsb
        ret

        .macro 말 이름, 글
\이름:  .byte 7001f - 7000f
7000:   .ascii "\글"
7001:
        .endm

        말 말머리, "실행 오류: "
        말 말여는, "["
        말 말행, "행] "
        말 말번호, " — 번호 "
        말 말길이, ", 길이 "
        말 말시작, " — 시작 "
        말 말끝, ", 끝 "
        말 말따옴, " — \""
        말 말닫음, "\""
        말 말줄임, "…\""
        말 말못얻음, "실행 오류: 기억할 자리를 얻을 수 없다\n"

        말 까닭1, "셈이 64비트를 넘쳤다"
        말 까닭2, "0으로 나눴다"
        말 까닭3, "열 번호가 벗어났다"
        말 까닭4, "열의 길이가 0보다 작다"
        말 까닭5, "글과 열을 둘 자리가 모자란다"
        말 까닭6, "집 주소가 벗어났다"
        말 까닭7, "묶음을 너무 깊이 불렀다"
        말 까닭8, "읽을 수 없는 파일이다"
        말 까닭9, "쓸 수 없는 파일이다"
        말 까닭10, "열리지 않은 파일이다"
        말 까닭11, "집 밖을 건드렸다"
        말 까닭12, "각각으로 도는 동안 열이 짧아졌다"
        말 까닭16, "글자 번호가 벗어났다"
        말 까닭17, "수로 바꿀 수 없는 글이다"
        말 까닭18, "그런 번호의 글자는 없다"
        말 까닭19, "입력이 끝나 더 읽을 줄이 없다"
        말 까닭20, "깨진 글자다. UTF-8 로 적은 글이 아니다"
        말 까닭21, "자르는 끝이 시작보다 앞이다"
        말 까닭22, "빈 열에서는 꺼낼 것이 없다"
        말 까닭23, "무작위로 뽑을 범위가 거꾸로다"
        말 까닭24, "무작위 수를 얻을 수 없다"
        말 까닭25, "소수에 담기에는 너무 큰 수다"
        말 까닭26, "날짜가 아닌 글이다. 2026-12-31 처럼 적는다"
        말 까닭27, "날짜는 0001-01-01 부터 9999-12-31 까지다"

        .balign 8
까닭표: .quad 까닭11, 까닭1, 까닭2, 까닭3, 까닭4, 까닭5, 까닭6, 까닭7
        .quad 까닭8, 까닭9, 까닭10, 까닭11, 까닭12, 까닭11, 까닭11, 까닭11
        .quad 까닭16, 까닭17, 까닭18, 까닭19, 까닭20, 까닭21, 까닭22, 까닭23, 까닭24, 까닭25, 까닭26, 까닭27
