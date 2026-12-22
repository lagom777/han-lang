# 가나다 뼈 — 모든 낳은 ELF 안에 들어가는 손.
# 숫자 명령이 기계어가 된 뒤, 이 손이 출력·집·파일을 연다. 멈춘 까닭도 이 손이 알린다.
# C 없음. 시스템호출만.
#
# 낳은 기계어가 쥐고 있는 칸: r15=값 더미 r13=값 수 rbx=이름 칸 rbp=막 r10=다음 막 r9=얇은 인자.
# 여기 손들은 그 여섯을 건드리지 않는다.

        .intel_syntax noprefix
        .include "시드/터.s"
        .global _start

        .text
표:                                     # 차례는 터.s 의 표_* 와 같다
        .quad 출력수
        .quad 조용히끝
        .quad 열만들기손
        .quad 인수열기손
        .quad 인수만들기손
시작곳: .quad 0
줄표곳: .quad 0                         # (기계어 주소 u32, 원문 줄 u32) 가 주소 차례로
줄표끝: .quad 0

_start:
        mov rax, [rsp]
        mov [ARGC], rax
        lea rax, [rsp + 8]
        mov [ARGV], rax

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
        mov r10d, 32
        jmp qword ptr [rip + 시작곳]

울타리:
        mov esi, 4096
        xor edx, edx                    # PROT_NONE
        mov eax, 10                     # mprotect
        syscall
        ret

        .balign 8
신호더미:                               # stack_t
        .quad SIGSTK, 0, SIGSTKSZ
신호손:                                 # SA_SIGINFO | SA_RESTORER | SA_ONSTACK
        .quad 함정, 0x0C000004, 함정, 0

# rax 를 십진수로 찍고 줄을 바꾼다
출력수:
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
        js 1f
        ret
1:      mov edi, 까닭_쓰기
        jmp 손오류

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

# rax = 길이 → rax = 새 열의 집 주소. [길이][칸 × 길이]
열만들기손:
        test rax, rax
        js 1f
        cmp rax, HEAPSZ / 8
        ja 2f
        mov rdx, [HEAPCUR]
        lea rcx, [rdx + rax * 8 + 8]
        cmp rcx, HEAPSZ
        ja 2f
        mov [HEAPCUR], rcx
        mov [rdx + HEAP], rax
        mov rax, rdx
        ret
1:      mov edi, 까닭_열크기
        jmp 손오류
2:      mov edi, 까닭_집가득
        jmp 손오류

# rax = 몇째 인수 → rax = 핸들. 없는 인수나 못 여는 파일이면 음수
인수열기손:
        xor esi, esi
        xor edx, edx
        jmp 1f
인수만들기손:
        mov esi, 577                    # 쓰기 | 만들기 | 비우기
        mov edx, 420                    # 0644
1:      test rax, rax
        js 2f
        inc rax
        cmp rax, [ARGC]
        jae 2f
        mov rcx, [ARGV]
        mov rdi, [rcx + rax * 8]
        mov eax, 2
        syscall
        ret
2:      mov rax, -1
        ret

# ======== 멈춘 까닭 알리기 ========

# 손 안에서 생긴 오류: edi = 까닭, [rsp] = 이 손을 부른 기계어
손오류:
        mov ebp, edi
        pop rax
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
        mov r8d, 8
3:      mov rax, [rbx]
        add rbx, 8
        call 줄구하기
        test r14d, r14d
        jnz 알림
        dec r8d
        jnz 3b

# ebp = 까닭, r14d = 줄(0 이면 모름), r12·r13 = 열 번호·길이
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
        cmp ebp, 까닭_열번호
        jne 2f
        lea rsi, [rip + 말번호]
        call 붙임
        mov rax, r12
        call 붙수
        lea rsi, [rip + 말길이]
        call 붙임
        mov rax, r13
        call 붙수
2:      mov byte ptr [rdi], 10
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

        말 까닭1, "셈이 64비트를 넘쳤다"
        말 까닭2, "0으로 나눴다"
        말 까닭3, "열 번호가 벗어났다"
        말 까닭4, "열의 길이가 0보다 작다"
        말 까닭5, "집이 가득 찼다"
        말 까닭6, "집 주소가 벗어났다"
        말 까닭7, "묶음을 너무 깊이 불렀다"
        말 까닭8, "읽을 수 없는 파일이다"
        말 까닭9, "쓸 수 없는 파일이다"
        말 까닭10, "열리지 않은 파일이다"
        말 까닭11, "열이 아닌 것을 열로 썼다"
        말 까닭12, "집 밖을 건드렸다"

        .balign 8
까닭표: .quad 까닭12, 까닭1, 까닭2, 까닭3, 까닭4, 까닭5, 까닭6, 까닭7
        .quad 까닭8, 까닭9, 까닭10, 까닭11, 까닭12, 까닭12, 까닭12, 까닭12
