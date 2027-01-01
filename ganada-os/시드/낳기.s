# 가나다 낳기 — .ㄱㅂ 숫자열 → x86-64 ELF
# 가상 해석 없음. CPU가 바로 달린다.
#
# 같은 낳음을 두 판 돌린다. 첫 판은 명령마다 기계어가 놓일 자리를 재고, 둘째 판은 그 자리로
# 점프를 메운다. 크기를 따로 적어 두지 않으니 잰 것과 낸 것이 어긋날 수 없다.
#
# 낳는 손이 쥔 칸: r15=숫자열 r11=읽는 곳 r9=끝 · r14=낼 곳 r12=낸 길이 · rbx=자리표
# 낳은 기계어가 쥔 칸: r15=값 더미 r13=값 수 rbx=이름 칸 rbp=막 r10=다음 막 r9=얇은 인자

        .intel_syntax noprefix
        .include "시드/터.s"
        .global _start

        .equ IRMAX,  0x200000           # 숫자열은 2MB 까지
        .equ OUTMAX, DATA - BASE        # ELF 는 빈 칸 앞까지(12MB)
        .equ OUTPAD, 0x8000             # 명령 하나가 넉넉히 들어갈 자리
        .equ 구멍,   0x7fffffff         # 나중에 메울 4바이트

        .bss
        .balign 8
inbuf:  .space IRMAX + 16
outbuf: .space OUTMAX + IRMAX
mapbuf: .space (IRMAX + 1) * 4          # 숫자열 자리 → ELF 안 자리
다음표적: .space (IRMAX + 1) * 4        # 그 자리나 그 뒤에서 처음 뛰어드는 자리
표적표: .space IRMAX + 16               # 1 = 점프나 부르기가 뛰어드는 자리
부름표: .space IRMAX + 16               # 1 = 묶음의 첫 자리
한인표: .space IRMAX + 16               # 1 = 얇은 묶음의 안
진입표: .space IRMAX + 16               # 1 = 얇은 묶음의 첫 자리
슬롯표: .space IRMAX + 16               # 얇은 묶음의 인자 칸. 255 = 인자 없음
낳은줄: .space IRMAX * 2                # (기계어 주소 u32, 원문 줄 u32)
글칸:   .space IRMAX * 4                # 원문의 글들: [길이 u64][바이트들][\n] 을 8의 배수로
얇은중: .quad 0
얇슬롯: .quad 0
줄표:   .quad 0                         # 숫자열 끝에 실려 온 (자리 u32, 줄 u32)
줄수:   .quad 0
줄차례: .quad 0
지금줄: .quad 0
낳은줄수: .quad 0
글쓴:   .quad 0                         # 글칸에 쓴 바이트
글밑:   .quad 0                         # 글칸이 놓일 주소. 첫 판이 끝나야 안다
둘째판: .quad 0

# 바로 뒤에 적은 기계어를 그대로 베껴 낸다:  내 … 끝
        .macro 내
        call 낸다
        .byte 7001f - 7000f
7000:
        .endm
        .macro 끝
7001:
        .endm

# 방금 낸 기계어의 끝에서 \뒤 바이트 앞 구멍에 이름 칸 \칸 의 자리를 메운다
        .macro 칸메움 칸=ecx, 뒤=4
        mov eax, \칸
        shl eax, 3
        mov [r14 + r12 - \뒤], eax
        .endm

# 조건이 맞으면 까닭을 들고 멈추는 점프: jcc 함정주소
        .macro 함정 조건, 까닭
        내
        .byte 0x0f, \조건
        끝
        mov edi, \까닭
        call 함정자리
        .endm
        .equ 넘치면,   0x80             # jo
        .equ 크거나같, 0x83             # jae (부호 없이)
        .equ 같으면,   0x84             # je
        .equ 음수면,   0x88             # js

        .text
뼈물:
        .incbin "산출/뼈.bin"
뼈끝:
        .equ 뼈길이, 뼈끝 - 뼈물

_start:
        cmp qword ptr [rsp], 3
        jge 1f
        lea rsi, [rip + 말쓰임]
        mov edi, 2
        jmp 그만
1:      lea r15, [rip + inbuf]
        lea rbx, [rip + mapbuf]
        lea r14, [rip + outbuf]
        mov rdi, [rsp + 16]
        call 읽어들임
        call 줄표떼기
        call 분석
        call 한판
        mov r13, r12
        # 기계어 뒤에 줄표, 그 뒤에 글칸이 온다
        mov rax, [rip + 낳은줄수]
        lea rax, [r12 + rax * 8 + BASE + 7]
        and rax, -8
        mov [rip + 글밑], rax
        mov qword ptr [rip + 둘째판], 1
        call 한판
        cmp r12, r13
        jne 깨짐
        call 줄표싣기
        call 글칸싣기
        call 머리쓰기
        mov rdi, [rsp + 24]
        call 써내기
        xor edi, edi
        mov eax, 60
        syscall

# ======== 파일 ========
읽어들임:
        mov eax, 2
        xor esi, esi
        xor edx, edx
        syscall
        test rax, rax
        js 못엶
        mov r8, rax
        xor r9d, r9d
1:      mov rdi, r8
        lea rsi, [r15 + r9]
        mov edx, IRMAX + 1
        sub rdx, r9
        jz 너무큼
        xor eax, eax
        syscall
        test rax, rax
        js 못엶
        jz 2f
        add r9, rax
        jmp 1b
2:      cmp r9, 1
        jb 깨짐
        mov rdi, r8
        mov eax, 3
        syscall
        ret

써내기:
        mov eax, 2
        mov esi, 577                    # 쓰기 | 만들기 | 비우기
        mov edx, 493                    # 0755
        syscall
        test rax, rax
        js 못씀
        mov r8, rax
        xor r13d, r13d
1:      mov rdi, r8
        lea rsi, [r14 + r13]
        mov rdx, r12
        sub rdx, r13
        jz 2f
        mov eax, 1
        syscall
        test rax, rax
        jle 못씀
        add r13, rax
        jmp 1b
2:      mov rdi, r8
        mov eax, 3
        syscall
        test rax, rax
        js 못씀
        ret

못엶:   lea rsi, [rip + 말못엶]
        jmp 1f
못씀:   lea rsi, [rip + 말못씀]
        jmp 1f
너무큼: lea rsi, [rip + 말너무큼]
        jmp 1f
깨짐:   lea rsi, [rip + 말깨짐]
1:      mov edi, 1
# rsi = 길이 한 바이트 + 글, edi = 종료값
그만:
        mov r13d, edi
        movzx edx, byte ptr [rsi]
        inc rsi
        mov edi, 2
        mov eax, 1
        syscall
        mov edi, r13d
        mov eax, 60
        syscall

        .macro 말 이름, 글
\이름:  .byte 7001f - 7000f
7000:   .ascii "\글\n"
7001:
        .endm
        말 말쓰임,   "쓰임: 낳기 숫자열.ㄱㅂ 낼파일"
        말 말못엶,   "낳기 오류: 숫자열 파일을 읽을 수 없다"
        말 말못씀,   "낳기 오류: 낼 파일을 쓸 수 없다"
        말 말너무큼, "낳기 오류: 프로그램이 너무 크다"
        말 말깨짐,   "낳기 오류: 숫자열이 잘못됐다"

# ======== 숫자열 훑기 ========

# IR 한 명령을 건너뛴다. r11 만 움직인다 (rax·rcx 는 버린다)
건너뛰기:
        cmp r11, r9
        jae 깨짐
        movzx eax, byte ptr [r15 + r11]
        inc r11
        cmp eax, 1
        je 건너8
        cmp eax, 3
        je 건너글
        cmp eax, 10
        je 건너4
        cmp eax, 11
        je 건너4
        cmp eax, 12
        je 건너1
        cmp eax, 13
        je 건너1
        cmp eax, 19
        je 건너4
        cmp eax, 21
        je 건너글
        cmp eax, 22
        je 건너글
        cmp eax, 42
        je 건너글
        cmp eax, 43
        je 건너1
        cmp eax, 45
        je 건너2
        cmp eax, 46
        je 건너1
        ret
건너8:  add r11, 8
        ret
건너4:  add r11, 4
        ret
건너2:  inc r11
건너1:  inc r11
        ret
건너글: mov ecx, [r15 + r11]
        lea r11, [r11 + rcx + 4]
        ret

# 숫자열 끝의 줄표를 떼어 낸다: 41, u32 개수, (u32 자리, u32 줄) × 개수. 없어도 된다
줄표떼기:
        xor r11d, r11d
1:      cmp r11, r9
        je 2f
        ja 깨짐
        cmp byte ptr [r15 + r11], 41
        je 3f
        call 건너뛰기
        jmp 1b
2:      ret
3:      lea rsi, [r11 + 5]
        cmp rsi, r9
        ja 깨짐
        mov ecx, [r15 + r11 + 1]
        lea rdx, [rsi + rcx * 8]
        cmp rdx, r9
        jne 깨짐
        mov [rip + 줄수], rcx
        add rsi, r15
        mov [rip + 줄표], rsi
        mov r9, r11
        ret

분석:
        # 뛰어드는 자리를 적는다. 여러 명령을 하나로 합칠 때 그 가운데로 뛰어드는 일이 없어야 한다
        xor r11d, r11d
1:      cmp r11, r9
        jae 4f
        movzx r8d, byte ptr [r15 + r11]
        cmp r8d, 10
        je 2f
        cmp r8d, 11
        je 2f
        cmp r8d, 19
        jne 3f
2:      movsxd rcx, dword ptr [r15 + r11 + 1]
        lea rcx, [rcx + r11 + 5]
        cmp rcx, r9
        jae 깨짐
        lea rdx, [rip + 표적표]
        mov byte ptr [rdx + rcx], 1
        cmp r8d, 19
        jne 3f
        lea rdx, [rip + 부름표]
        mov byte ptr [rdx + rcx], 1
3:      call 건너뛰기
        jmp 1b
4:      # 뒤에서부터: 여기나 이 뒤에서 처음 뛰어드는 자리
        lea rsi, [rip + 표적표]
        lea rdi, [rip + 다음표적]
        mov rcx, r9
        mov eax, r9d
5:      mov [rdi + rcx * 4], eax
        test rcx, rcx
        jz 6f
        dec rcx
        cmp byte ptr [rsi + rcx], 0
        cmovne eax, ecx
        jmp 5b
6:      # 묶음마다 [r12, r13)
        lea rdi, [rip + 부름표]
        xor r12d, r12d
7:      cmp r12, r9
        jae 9f
        cmp byte ptr [rdi + r12], 0
        jne 8f
        inc r12
        jmp 7b
8:      mov r13, r12
10:     inc r13
        cmp r13, r9
        jae 11f
        cmp byte ptr [rdi + r13], 0
        je 10b
11:     call 얇은지
        lea rdi, [rip + 부름표]
        mov r12, r13
        jmp 7b
9:      ret

# 0·1인자이고 칸이 인자뿐인 묶음 → 얇은 부르기 (rdi 로 받아 r9 에 두고 rax 로 돌려준다. 막 없음)
얇은지:
        mov r11, r12
        xor r8d, r8d                    # 맨 앞에 이어진 13 의 수 = 인자 수
        mov r10d, 255
1:      cmp r11, r13
        jae 2f
        cmp byte ptr [r15 + r11], 13
        jne 2f
        inc r8
        cmp r8, 1
        ja 6f
        movzx r10d, byte ptr [r15 + r11 + 1]
        add r11, 2
        jmp 1b
2:      # 본문이 다른 칸을 쓰면 두껍다
        mov r11, r12
3:      cmp r11, r13
        jae 5f
        movzx eax, byte ptr [r15 + r11]
        cmp eax, 45                     # 45·46 은 이름 칸의 주소가 있어야 한다
        jae 6f
        cmp eax, 12
        je 4f
        cmp eax, 13
        jne 7f
4:      movzx eax, byte ptr [r15 + r11 + 1]
        cmp eax, r10d
        jne 6f
        cmp r10d, 255
        je 6f
7:      call 건너뛰기
        jmp 3b
5:      lea rdx, [rip + 진입표]
        mov byte ptr [rdx + r12], 1
        lea rdx, [rip + 슬롯표]
        mov [rdx + r12], r10b
        lea rdi, [rip + 한인표]
        add rdi, r12
        mov rcx, r13
        sub rcx, r12
        mov al, 1
        rep stosb
6:      ret

# ======== 한 판 ========
한판:
        mov r12d, HDR + 뼈길이
        xor r11d, r11d
        mov qword ptr [rip + 줄차례], 0
        mov qword ptr [rip + 지금줄], 0
        mov qword ptr [rip + 낳은줄수], 0
        mov qword ptr [rip + 글쓴], 0
1:      cmp r11, r9
        je 2f
        ja 깨짐
        mov [rbx + r11 * 4], r12d
        call 줄생신
        call 얇생신
        movzx eax, byte ptr [r15 + r11]
        inc r11
        cmp eax, 46
        ja 깨짐
        lea rcx, [rip + 낳기타]
        call qword ptr [rcx + rax * 8]
        cmp r12, OUTMAX - OUTPAD
        ja 너무큼
        jmp 1b
2:      ret

# r11 에 놓인 명령의 원문 줄을 지금줄에 둔다
줄생신:
        mov rax, [rip + 줄차례]
        cmp rax, [rip + 줄수]
        jae 3f
        mov rsi, [rip + 줄표]
        mov edx, [rsi + rax * 8]
        cmp rdx, r11
        ja 3f
        mov edx, [rsi + rax * 8 + 4]
        mov [rip + 지금줄], rdx
        inc rax
        mov [rip + 줄차례], rax
        # 낳은 줄표: 같은 기계어 자리에서 시작한 줄이 여럿이면 마지막 것
        lea rdi, [rip + 낳은줄]
        lea ecx, [r12 + BASE]
        mov rax, [rip + 낳은줄수]
        test rax, rax
        jz 1f
        cmp [rdi + rax * 8 - 8], ecx
        jne 1f
        dec rax
1:      cmp rax, IRMAX / 4
        jae 너무큼
        mov [rdi + rax * 8], ecx
        mov [rdi + rax * 8 + 4], edx
        inc rax
        mov [rip + 낳은줄수], rax
        jmp 줄생신
3:      ret

# rdx = 숫자열 자리 → eax = 그 명령의 원문 줄 (지금 자리보다 앞서 본다)
줄보기:
        mov eax, [rip + 지금줄]
        mov rdi, [rip + 줄차례]
1:      cmp rdi, [rip + 줄수]
        jae 2f
        mov rsi, [rip + 줄표]
        mov esi, [rsi + rdi * 8]
        cmp rsi, rdx
        ja 2f
        mov rsi, [rip + 줄표]
        mov eax, [rsi + rdi * 8 + 4]
        inc rdi
        jmp 1b
2:      ret

얇생신:
        lea rdi, [rip + 한인표]
        cmp byte ptr [rdi + r11], 0
        jne 1f
        mov qword ptr [rip + 얇은중], 0
        ret
1:      lea rdi, [rip + 진입표]
        cmp byte ptr [rdi + r11], 0
        je 2f
        mov qword ptr [rip + 얇은중], 1
        lea rdi, [rip + 슬롯표]
        movzx eax, byte ptr [rdi + r11]
        mov [rip + 얇슬롯], rax
2:      ret

# ======== 내는 손 ========

# 부른 자리 뒤의 [길이 한 바이트][기계어] 를 베끼고 그 뒤로 돌아간다. 칸을 하나도 버리지 않는다
낸다:
        push rsi
        push rcx
        push rdi
        mov rsi, [rsp + 24]
        movzx ecx, byte ptr [rsi]
        inc rsi
        lea rdi, [r14 + r12]
        add r12, rcx
        rep movsb
        mov [rsp + 24], rsi
        pop rdi
        pop rcx
        pop rsi
        ret

넣기32:
        mov [r14 + r12], eax
        add r12, 4
        ret

# rdi = 기계어 주소 → 그리로 가는 상대 4바이트
상대32:
        lea rax, [r12 + BASE + 4]
        sub rdi, rax
        mov [r14 + r12], edi
        add r12, 4
        ret

# rdx = 숫자열 자리 → 그 명령의 기계어로 가는 상대 4바이트
목표32:
        cmp rdx, r9
        jae 깨짐
        mov edi, [rbx + rdx * 4]
        test edi, edi
        jnz 1f
        cmp qword ptr [rip + 둘째판], 0 # 첫 판에서는 아직 모르는 앞쪽 자리다
        jne 깨짐
1:      add rdi, BASE
        jmp 상대32

# edi = 까닭 → 지금 줄의 함정으로 가는 상대 4바이트
함정자리:
        mov eax, [rip + 지금줄]
        shl eax, 4
        lea rdi, [rdi + rax + TRAP]
        jmp 상대32

# rdi = 표 안의 자리 → 뼈의 손을 부른다
손부름:
        내
        .byte 0xe8
        끝
        lea rax, [rip + 뼈물]
        mov rdi, [rax + rdi]
        jmp 상대32

# rax 를 값 더미에 올린다 / 값 더미 꼭대기를 rax 로 내린다
올림:
        내
        mov [r15 + r13 * 8], rax
        inc r13
        끝
        ret
내림:
        내
        dec r13
        mov rax, [r15 + r13 * 8]
        끝
        ret

# rcx 바이트를 숫자열에서 그대로 옮긴다 (글과 경로)
글옮김:
        lea rsi, [r15 + r11]
        add r11, rcx
        cmp r11, r9
        ja 깨짐
        lea rax, [r12 + rcx]
        cmp rax, OUTMAX - OUTPAD
        ja 너무큼
        lea rdi, [r14 + r12]
        add r12, rcx
        rep movsb
        ret

        .balign 8
낳기타:
        .quad e0,e1,e2,e3,e4,e5,e6,e7,e8,e9
        .quad e10,e11,e12,e13,e14,e15,e16,e17,e18,e19
        .quad e20,e21,e22,e23,e24,e25,e26,e27,e28,e29
        .quad e30,e31,e32,e33,e34,e35,e36,e37,e38,e39
        .quad e40,깨짐,e42,e43,e44,e45,e46

# ---- 0 끝 ----
e0:
        내
        mov eax, 60
        xor edi, edi
        syscall
        끝
        ret

# ---- 1 정수넣기 ----
e1:
        mov rax, [r15 + r11]
        add r11, 8
        movsxd rcx, eax
        cmp rcx, rax
        jne 1f
        내
        mov qword ptr [r15 + r13 * 8], 구멍
        inc r13
        끝
        mov [r14 + r12 - 7], eax
        ret
1:      내
        .byte 0x48, 0xb8                # movabs rax, 뒤의 8바이트
        끝
        mov [r14 + r12], rax
        add r12, 8
        jmp 올림

# ---- 2 정수쓰기 ----
e2:
        call 내림
        mov edi, 표_출력수
        jmp 손부름

# ---- 3 글쓰기: 글과 줄바꿈을 한 번에 찍는다 ----
e3:
        mov ecx, [r15 + r11]
        add r11, 4
        lea r8d, [rcx + 1]
        내
        mov eax, 1
        mov edi, 1
        lea rsi, [rip + 21]             # 아래 mov 5 · syscall 2 · test 3 · js 6 · jmp 5 를 넘어 글로
        mov edx, 구멍
        syscall
        test rax, rax
        끝
        mov [r14 + r12 - 9], r8d
        함정 음수면, 까닭_쓰기
        내
        .byte 0xe9
        끝
        mov eax, r8d
        call 넣기32
        call 글옮김
        내
        .byte 10
        끝
        ret

# ---- 4 5 6 더하기 빼기 곱하기 ----
e4:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        add [r15 + r13 * 8 - 8], rcx
        끝
        함정 넘치면, 까닭_넘침
        ret
e5:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        sub [r15 + r13 * 8 - 8], rcx
        끝
        함정 넘치면, 까닭_넘침
        ret
e6:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        mov rax, [r15 + r13 * 8 - 8]
        imul rax, rcx
        mov [r15 + r13 * 8 - 8], rax
        끝
        함정 넘치면, 까닭_넘침
        ret

# ---- 7 나누기 · 18 나머지. CPU 의 idiv 는 가장 작은 수 / -1 에서 죽으므로 -1 은 따로 간다 ----
나눔앞:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        mov rax, [r15 + r13 * 8 - 8]
        test rcx, rcx
        끝
        함정 같으면, 까닭_영
        ret
e7:
        call 나눔앞
        내
        cmp rcx, -1
        jne .+13                        # neg 3 · jo 6 · jmp 2 를 넘는다
        neg rax
        끝
        함정 넘치면, 까닭_넘침
        내
        jmp .+7                         # cqo 2 · idiv 3 을 넘는다
        cqo
        idiv rcx
        mov [r15 + r13 * 8 - 8], rax
        끝
        ret
e18:
        call 나눔앞
        내
        xor edx, edx                    # -1 로 나눈 나머지는 언제나 0
        cmp rcx, -1
        je 1f
        cqo
        idiv rcx
1:      mov [r15 + r13 * 8 - 8], rdx
        끝
        ret

# ---- 8 복제 · 9 버림 ----
e8:
        내
        mov rax, [r15 + r13 * 8 - 8]
        mov [r15 + r13 * 8], rax
        inc r13
        끝
        ret
e9:
        내
        dec r13
        끝
        ret

# ---- 10 점프 · 11 영이면점프 ----
e10:
        movsxd rdx, dword ptr [r15 + r11]
        add r11, 4
        add rdx, r11
        내
        .byte 0xe9
        끝
        jmp 목표32
e11:
        movsxd rdx, dword ptr [r15 + r11]
        add r11, 4
        add rdx, r11
        내
        dec r13
        cmp qword ptr [r15 + r13 * 8], 0
        .byte 0x0f, 0x84
        끝
        jmp 목표32

# ---- 12 꺼내기 ----
# 뒤따르는 명령까지 한 번에 낼 수 있는 꼴이면 합친다. rdx = 뛰어드는 자리가 없는 바이트 수라서
# "rdx >= 꼴의 길이" 하나로 숫자열의 끝과 점프 표적을 함께 지킨다.
e12:
        movzx ecx, byte ptr [r15 + r11]
        inc r11
        lea rdx, [rip + 다음표적]
        mov edx, [rdx + r11 * 4]
        sub rdx, r11
        lea rsi, [r15 + r11]
        cmp qword ptr [rip + 얇은중], 0
        jne 얇은꺼냄

        # 합 += 이        12 합 · 12 이 · 4 · 13 합
        cmp rdx, 5
        jb 그냥꺼냄
        cmp byte ptr [rsi], 12
        jne 1f
        cmp byte ptr [rsi + 2], 4
        jne 그냥꺼냄
        cmp byte ptr [rsi + 3], 13
        jne 그냥꺼냄
        cmp byte ptr [rsi + 4], cl
        jne 그냥꺼냄
        movzx r8d, byte ptr [rsi + 1]
        add r11, 5
        내
        mov rax, [rbx + rbp * 8 + 구멍]
        끝
        칸메움 r8d
        내
        add [rbx + rbp * 8 + 구멍], rax
        끝
        칸메움
        함정 넘치면, 까닭_넘침
        ret

1:      # 여기부터는 뒤에 정수가 온다: r8 = 그 정수
        cmp rdx, 10
        jb 그냥꺼냄
        cmp byte ptr [rsi], 1
        jne 그냥꺼냄
        mov r8, [rsi + 1]
        movsxd rax, r8d
        cmp rax, r8
        jne 그냥꺼냄

        # 동안 이 < 끝 { 합 += 이 · 이 += 1 }
        cmp rdx, 41
        jb 2f
        call 고리냐
        jne 2f
        movzx r10d, byte ptr [rsi + 16]
        lea rdx, [r11 + 15]
        call 줄보기                     # 넘치는 곳은 "합 += 이" 줄이다
        push qword ptr [rip + 지금줄]
        mov [rip + 지금줄], rax
        add r11, 41
        내
        mov r12, [rbx + rbp * 8 + 구멍]
        끝
        칸메움
        내
        mov r14, [rbx + rbp * 8 + 구멍]
        끝
        칸메움 r10d
        내
        mov rcx, 구멍
        끝
        mov [r14 + r12 - 4], r8d
        내
        cmp r12, rcx
        jge .+19                        # add 3 · jo 6 · inc 3 · cmp 3 · jl 2 를 넘는다
        add r14, r12
        끝
        함정 넘치면, 까닭_넘침
        내
        inc r12
        cmp r12, rcx
        jl .-15                         # inc · cmp 를 거꾸로 넘어 add 로
        끝
        내
        mov [rbx + rbp * 8 + 구멍], r12
        끝
        칸메움
        내
        mov [rbx + rbp * 8 + 구멍], r14
        끝
        칸메움 r10d
        pop qword ptr [rip + 지금줄]
        ret

2:      # 이 += 수        12 이 · 1 수 · 4 · 13 이
        cmp rdx, 12
        jb 4f
        cmp byte ptr [rsi + 9], 4
        jne 3f
        cmp byte ptr [rsi + 10], 13
        jne 3f
        cmp byte ptr [rsi + 11], cl
        jne 3f
        add r11, 12
        내
        add qword ptr [rbx + rbp * 8 + 구멍], 구멍
        끝
        mov [r14 + r12 - 4], r8d
        칸메움 ecx, 8
        함정 넘치면, 까닭_넘침
        ret

3:      # 만약 이 == 수    12 이 · 1 수 · 14/15/16 · 11 어디
        cmp rdx, 15
        jb 4f
        call 비교냐
        jne 4f
        add r11, 15
        내
        cmp qword ptr [rbx + rbp * 8 + 구멍], 구멍
        끝
        mov [r14 + r12 - 4], r8d
        칸메움 ecx, 8
        jmp 비교점프

4:      # 이 + 수 · 이 - 수
        call 더빼냐
        jne 그냥꺼냄
        add r11, 10
        내
        mov rax, [rbx + rbp * 8 + 구멍]
        끝
        칸메움
        call 더빼기
        함정 넘치면, 까닭_넘침
        jmp 올림

그냥꺼냄:
        내
        mov rax, [rbx + rbp * 8 + 구멍]
        끝
        칸메움
        jmp 올림

# rsi 뒤가 고리 꼴인가 → 맞으면 je. 뛰어가는 곳까지 맞아야 한다: 아니면 만약·아니면 이나
# 바깥 고리의 계속이 고리로 바뀐다
고리냐:
        cmp byte ptr [rsi + 9], 15
        jne 1f
        cmp byte ptr [rsi + 10], 11
        jne 1f
        cmp dword ptr [rsi + 11], 26    # 끝나면 이 꼴 바로 뒤로
        jne 1f
        cmp byte ptr [rsi + 15], 12
        jne 1f
        cmp byte ptr [rsi + 16], cl
        je 2f
        cmp byte ptr [rsi + 17], 12
        jne 1f
        cmp byte ptr [rsi + 18], cl
        jne 1f
        cmp byte ptr [rsi + 19], 4
        jne 1f
        cmp byte ptr [rsi + 20], 13
        jne 1f
        mov al, [rsi + 16]
        cmp byte ptr [rsi + 21], al
        jne 1f
        cmp byte ptr [rsi + 22], 12
        jne 1f
        cmp byte ptr [rsi + 23], cl
        jne 1f
        cmp byte ptr [rsi + 24], 1
        jne 1f
        cmp qword ptr [rsi + 25], 1
        jne 1f
        cmp byte ptr [rsi + 33], 4
        jne 1f
        cmp byte ptr [rsi + 34], 13
        jne 1f
        cmp byte ptr [rsi + 35], cl
        jne 1f
        cmp byte ptr [rsi + 36], 10
        jne 1f
        cmp dword ptr [rsi + 37], -43   # 돌아가는 곳은 이 꼴의 처음
1:      ret
2:      test rsi, rsi                   # 아니다(jne)
        ret

# rsi 뒤의 정수 다음이 비교와 영이면점프인가 → 맞으면 je, r10d = 비교
비교냐:
        movzx r10d, byte ptr [rsi + 9]
        lea eax, [r10 - 14]
        cmp eax, 2
        ja 1f
        cmp byte ptr [rsi + 10], 11
1:      ret

# 비교가 거짓이면 뛴다. r10d = 14 같다 · 15 작다 · 16 크다. r11 은 이미 꼴 뒤에 있다
비교점프:
        movsxd rdx, dword ptr [r15 + r11 - 4]
        add rdx, r11
        cmp r10d, 15
        je 1f
        ja 2f
        내
        .byte 0x0f, 0x85                # jne
        끝
        jmp 목표32
1:      내
        .byte 0x0f, 0x8d                # jge
        끝
        jmp 목표32
2:      내
        .byte 0x0f, 0x8e                # jle
        끝
        jmp 목표32

# rsi 뒤의 정수 다음이 더하기나 빼기인가 → 맞으면 je, r10d = 4 또는 5
더빼냐:
        movzx r10d, byte ptr [rsi + 9]
        cmp r10d, 4
        je 1f
        cmp r10d, 5
1:      ret

# rax 에 r8 을 더하거나(r10d=4) 뺀다(5)
더빼기:
        movsx eax, r8b
        cmp eax, r8d
        jne 2f
        cmp r10d, 5
        je 1f
        내
        add rax, 0x11
        끝
        mov [r14 + r12 - 1], r8b
        ret
1:      내
        sub rax, 0x11
        끝
        mov [r14 + r12 - 1], r8b
        ret
2:      cmp r10d, 5
        je 3f
        내
        add rax, 구멍
        끝
        mov [r14 + r12 - 4], r8d
        ret
3:      내
        sub rax, 구멍
        끝
        mov [r14 + r12 - 4], r8d
        ret

# ---- 12 꺼내기, 얇은 묶음 안: 인자가 r9 에 있다 ----
얇은꺼냄:
        # 돌려주기 수      12 수 · 20
        cmp rdx, 1
        jb 얇그냥
        cmp byte ptr [rsi], 20
        jne 1f
        inc r11
        내
        mov rax, r9
        ret
        끝
        ret

1:      cmp rdx, 10
        jb 얇그냥
        cmp byte ptr [rsi], 1
        jne 얇그냥
        mov r8, [rsi + 1]
        movsxd rax, r8d
        cmp rax, r8
        jne 얇그냥

        # 이 += 수
        cmp rdx, 12
        jb 4f
        cmp byte ptr [rsi + 9], 4
        jne 2f
        cmp byte ptr [rsi + 10], 13
        jne 2f
        add r11, 12
        내
        add r9, 구멍
        끝
        mov [r14 + r12 - 4], r8d
        함정 넘치면, 까닭_넘침
        ret

2:      cmp rdx, 15
        jb 4f
        # 만약 수 < 수
        call 비교냐
        jne 3f
        add r11, 15
        movsx eax, r8b
        cmp eax, r8d
        jne 5f
        내
        cmp r9, 0x11
        끝
        mov [r14 + r12 - 1], r8b
        jmp 비교점프
5:      내
        cmp r9, 구멍
        끝
        mov [r14 + r12 - 4], r8d
        jmp 비교점프

3:      # 묶음(수 - 1)     12 수 · 1 수 · 4/5 · 19 어디
        call 더빼냐
        jne 얇그냥
        cmp byte ptr [rsi + 10], 19
        jne 4f
        movsxd rax, dword ptr [rsi + 11]
        lea rax, [rax + r11 + 15]
        call 얇은인자냐
        jne 4f
        mov rcx, rax                    # 부를 묶음
        # 돌려주기 묶음(수 - 1) + 묶음(수 - 2)
        cmp rdx, 34
        jb 6f
        call 얇은쌍이냐
        je 얇은쌍
6:      add r11, 15
        내
        push r9
        mov rdi, r9
        끝
        call 인자더빼기
        내
        .byte 0xe8
        끝
        mov rdx, rcx
        call 목표32
        내
        pop r9
        끝
        jmp 올림

4:      call 더빼냐
        jne 얇그냥
        add r11, 10
        내
        mov rax, r9
        끝
        call 더빼기
        함정 넘치면, 까닭_넘침
        jmp 올림

얇그냥:
        내
        mov [r15 + r13 * 8], r9
        inc r13
        끝
        ret

# rax = 숫자열 자리가 인자 하나짜리 얇은 묶음의 첫 자리인가 → 맞으면 je
얇은인자냐:
        cmp rax, r9
        jae 1f
        lea rdi, [rip + 슬롯표]
        cmp byte ptr [rdi + rax], 255
        je 1f
        lea rdi, [rip + 진입표]
        cmp byte ptr [rdi + rax], 1
        ret
1:      test rsi, rsi                   # 아니다(jne)
        ret

# rsi+15 뒤가 "12 수 · 1 수 · 4/5 · 19 어디 · 4 · 20" 인가 → 맞으면 je, rax = 부를 묶음
얇은쌍이냐:
        cmp byte ptr [rsi + 15], 12
        jne 1f
        cmp byte ptr [rsi + 17], 1
        jne 1f
        movsx rax, byte ptr [rsi + 18]
        cmp rax, [rsi + 18]
        jne 1f
        cmp byte ptr [rsi + 26], 4
        je 2f
        cmp byte ptr [rsi + 26], 5
        jne 1f
2:      cmp byte ptr [rsi + 27], 19
        jne 1f
        cmp word ptr [rsi + 32], 0x1404 # 4 · 20
        jne 1f
        movsxd rax, dword ptr [rsi + 28]
        lea rax, [rax + r11 + 32]
        jmp 얇은인자냐
1:      ret

# 재귀 덧셈: 값 더미를 거치지 않는다. rcx = 앞 묶음, rax = 뒤 묶음, r8·r10d = 앞의 수와 부호
얇은쌍:
        push rax
        movzx eax, byte ptr [rsi + 26]
        push rax
        movsx rax, byte ptr [rsi + 18]
        push rax
        add r11, 34
        내
        push r9
        mov rdi, r9
        끝
        call 인자더빼기
        내
        .byte 0xe8
        끝
        mov rdx, rcx
        call 목표32
        내
        pop rdi
        push rax
        끝
        pop r8
        pop r10
        call 인자더빼기
        내
        .byte 0xe8
        끝
        pop rdx
        call 목표32
        내
        pop rdx
        add rax, rdx
        끝
        함정 넘치면, 까닭_넘침
        내
        ret
        끝
        ret

# 부를 묶음에 넘길 rdi 에 r8 을 더하거나 뺀다
인자더빼기:
        movsx eax, r8b
        cmp eax, r8d
        jne 2f
        cmp r10d, 5
        je 1f
        내
        add rdi, 0x11
        끝
        mov [r14 + r12 - 1], r8b
        jmp 4f
1:      내
        sub rdi, 0x11
        끝
        mov [r14 + r12 - 1], r8b
        jmp 4f
2:      cmp r10d, 5
        je 3f
        내
        add rdi, 구멍
        끝
        mov [r14 + r12 - 4], r8d
        jmp 4f
3:      내
        sub rdi, 구멍
        끝
        mov [r14 + r12 - 4], r8d
4:      함정 넘치면, 까닭_넘침
        ret

# ---- 13 넣기 ----
e13:
        movzx ecx, byte ptr [r15 + r11]
        lea rsi, [rip + 진입표]
        cmp byte ptr [rsi + r11 - 1], 1
        jne 1f
        inc r11                         # 얇은 묶음의 첫 명령: 인자를 받는다
        내
        mov r9, rdi
        끝
        ret
1:      inc r11
        cmp qword ptr [rip + 얇은중], 0
        je 2f
        내
        dec r13
        mov r9, [r15 + r13 * 8]
        끝
        ret
2:      call 내림
        내
        mov [rbx + rbp * 8 + 구멍], rax
        끝
        칸메움
        ret

# ---- 14 15 16 비교 · 17 아니다 ----
비교앞:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        xor eax, eax
        cmp [r15 + r13 * 8 - 8], rcx
        끝
        ret
비교뒤:
        내
        mov [r15 + r13 * 8 - 8], rax
        끝
        ret
e14:
        call 비교앞
        내
        sete al
        끝
        jmp 비교뒤
e15:
        call 비교앞
        내
        setl al
        끝
        jmp 비교뒤
e16:
        call 비교앞
        내
        setg al
        끝
        jmp 비교뒤
e17:
        내
        xor eax, eax
        cmp qword ptr [r15 + r13 * 8 - 8], 0
        sete al
        끝
        jmp 비교뒤

# ---- 19 부르기 ----
# r9(얇은 인자)는 부르는 쪽이 지킨다: 인자 있는 얇은 묶음 안에서만 살아 있다
e19:
        movsxd rcx, dword ptr [r15 + r11]
        add r11, 4
        add rcx, r11
        cmp rcx, r9
        jae 깨짐
        xor r8d, r8d
        cmp qword ptr [rip + 얇은중], 0
        je 1f
        cmp qword ptr [rip + 얇슬롯], 255
        je 1f
        inc r8d
        내
        push r9
        끝
1:      lea rsi, [rip + 진입표]
        cmp byte ptr [rsi + rcx], 1
        jne 3f
        lea rsi, [rip + 슬롯표]
        cmp byte ptr [rsi + rcx], 255
        je 2f
        내
        dec r13
        mov rdi, [r15 + r13 * 8]
        끝
2:      내
        .byte 0xe8
        끝
        mov rdx, rcx
        call 목표32
        jmp 4f
3:      # 두꺼운 부르기: 막 하나를 새로 쓴다
        내
        cmp r10, DEPTH * 칸수
        끝
        함정 크거나같, 까닭_깊이
        내
        push rbp
        mov rbp, r10
        add r10, 칸수
        .byte 0xe8
        끝
        mov rdx, rcx
        call 목표32
        내
        sub r10, 칸수
        pop rbp
        끝
4:      test r8d, r8d
        jz 올림
        내
        pop r9
        끝
        jmp 올림

# ---- 20 돌려주기 ----
e20:
        내
        dec r13
        mov rax, [r15 + r13 * 8]
        ret
        끝
        ret

# ---- 21 읽기열기 · 22 쓰기열기. 못 열면 음수를 올린다 ----
e21:
        내
        mov eax, 2
        xor esi, esi
        xor edx, edx
        끝
        jmp 1f
e22:
        내
        mov eax, 2
        mov esi, 577
        mov edx, 420
        끝
1:      mov ecx, [r15 + r11]
        add r11, 4
        내
        lea rdi, [rip + 14]             # syscall 2 · 올림 7 · jmp 5 를 넘어 경로로
        syscall
        mov [r15 + r13 * 8], rax
        inc r13
        .byte 0xe9
        끝
        lea eax, [rcx + 1]
        call 넣기32
        call 글옮김
        내
        .byte 0
        끝
        ret

# ---- 23 바이트읽기: 끝이면 -1 ----
e23:
        mov ecx, 손_읽기
        jmp 손내기

# ---- 24 바이트쓰기 ----
e24:
        내
        dec r13
        mov rax, [r15 + r13 * 8]
        mov [ONEBYTE], al
        dec r13
        mov rdi, [r15 + r13 * 8]
        mov eax, 1
        mov esi, ONEBYTE
        mov edx, 1
        syscall
        test rax, rax
        끝
        함정 음수면, 까닭_쓰기
        ret

# ---- 25 닫기 ----
e25:
        내
        dec r13
        mov rdi, [r15 + r13 * 8]
        mov eax, 3
        syscall
        test rax, rax
        끝
        함정 음수면, 까닭_닫기
        ret

# ---- 26 실패 ----
e26:
        mov edi, 표_실패
        jmp 손부름

# ---- 27 인수열기 · 28 인수만들기 ----
e27:
        call 내림
        mov edi, 표_인수열기
        call 손부름
        jmp 올림
e28:
        call 내림
        mov edi, 표_인수만들기
        call 손부름
        jmp 올림

# ---- 29 집읽기 · 30 집쓰기 ----
e29:
        내
        mov rax, [r15 + r13 * 8 - 8]
        cmp rax, HEAPSZ
        끝
        함정 크거나같, 까닭_집주소
        내
        movzx eax, byte ptr [rax + HEAP]
        mov [r15 + r13 * 8 - 8], rax
        끝
        ret
e30:
        내
        sub r13, 2
        mov rcx, [r15 + r13 * 8 + 8]
        mov rax, [r15 + r13 * 8]
        cmp rax, HEAPSZ
        끝
        함정 크거나같, 까닭_집주소
        내
        mov [rax + HEAP], cl
        끝
        ret

# ---- 31~36 비트 ----
e31:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        and [r15 + r13 * 8 - 8], rcx
        끝
        ret
e32:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        or [r15 + r13 * 8 - 8], rcx
        끝
        ret
e33:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        xor [r15 + r13 * 8 - 8], rcx
        끝
        ret
e34:
        내
        not qword ptr [r15 + r13 * 8 - 8]
        끝
        ret
e35:                                    # 자리 수는 CPU 가 아래 여섯 비트만 본다
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        shl qword ptr [r15 + r13 * 8 - 8], cl
        끝
        ret
e36:
        내
        dec r13
        mov rcx, [r15 + r13 * 8]
        sar qword ptr [r15 + r13 * 8 - 8], cl
        끝
        ret

# ---- 37~40·44 열: 값은 상자의 주소, 상자에는 몸 [길이][칸 × 길이] 의 주소가 들었다 ----
# 열인지는 묶기가 이미 살폈다. 여기서는 번호만 본다
e37:
        call 내림
        mov edi, 표_열만들기
        call 손부름
        jmp 올림
# rax = 열, rcx = 번호, r8d = 벗어났을 때의 까닭 → rax = 몸. 부호 없이 견주므로 음수 번호도 함께 걸린다.
# rsi = 길이 — 알림이 읽는다
열살핌:
        내
        mov rax, [rax]
        mov rsi, [rax]
        cmp rcx, rsi
        .byte 0x0f, 크거나같
        끝
        mov edi, r8d
        jmp 함정자리
e44:                                    # 각각이 차례로 읽는다. 번호가 벗어나면 도는 동안 짧아진 것이다
        mov r8d, 까닭_짧아짐
        jmp 1f
e38:
        mov r8d, 까닭_열번호
1:      내
        dec r13
        mov rcx, [r15 + r13 * 8]
        mov rax, [r15 + r13 * 8 - 8]
        끝
        call 열살핌
        내
        mov rax, [rax + rcx * 8 + 8]
        mov [r15 + r13 * 8 - 8], rax
        끝
        ret
e39:
        mov r8d, 까닭_열번호
        내
        sub r13, 3
        mov rdi, [r15 + r13 * 8 + 16]
        mov rcx, [r15 + r13 * 8 + 8]
        mov rax, [r15 + r13 * 8]
        끝
        call 열살핌
        내
        mov [rax + rcx * 8 + 8], rdi
        끝
        ret
e40:
        내
        mov rax, [r15 + r13 * 8 - 8]
        mov rax, [rax]
        mov rax, [rax]
        mov [r15 + r13 * 8 - 8], rax
        끝
        ret

# ---- 42 글넣기: 원문의 글은 기계어 뒤 글칸에 두고 그 주소를 올린다 ----
e42:
        mov ecx, [r15 + r11]
        add r11, 4
        mov r8, [rip + 글밑]
        add r8, [rip + 글쓴]
        내
        mov qword ptr [r15 + r13 * 8], 구멍
        inc r13
        끝
        mov [r14 + r12 - 7], r8d
        lea rsi, [r15 + r11]
        add r11, rcx
        cmp r11, r9
        ja 깨짐
        lea rdi, [rip + 글칸]
        add rdi, [rip + 글쓴]
        lea rax, [rcx + 16]             # 길이 8 + 줄바꿈 1 + 채움 7
        and rax, -8
        add [rip + 글쓴], rax
        mov [rdi], rcx
        add rdi, 8
        rep movsb
        mov byte ptr [rdi], 10
        ret

# ---- 43 손: 뼈의 손표에서 번호로 찾아 부른다 ----
e43:
        movzx ecx, byte ptr [r15 + r11]
        inc r11
        lea eax, [rcx - 1]
        cmp eax, 손수
        jae 깨짐
        lea eax, [rcx - 칸손]
        cmp eax, 1
        jbe 깨짐
# ecx = 손 번호
손내기:
        lea rax, [rip + 뼈물 + 표_손]
        mov r8, [rax + rcx * 8]
        mov r10, r8
        shr r10, 56                     # 아래 네 비트 = 인자 수, 그 위 한 비트 = 값이 있나
        mov ecx, r10d
        and ecx, 15
        cmp ecx, 2
        ja 3f
        je 2f
        test ecx, ecx                   # 받는 것이 없는 손: 오늘 지금 흐른초
        jz 4f
        내
        dec r13
        mov rdi, [r15 + r13 * 8]
        끝
        jmp 4f
2:      내
        sub r13, 2
        mov rdi, [r15 + r13 * 8]
        mov rsi, [r15 + r13 * 8 + 8]
        끝
        jmp 4f
3:      내
        sub r13, 3
        mov rdi, [r15 + r13 * 8]
        mov rsi, [r15 + r13 * 8 + 8]
        mov rdx, [r15 + r13 * 8 + 16]
        끝
4:      내
        .byte 0xe8
        끝
        mov edi, r8d
        call 상대32
        test r10d, 16
        jnz 올림
        ret

# ---- 45 이어넣기: 꼭대기의 것을 이름에 든 글 뒤에 잇는다. 손은 이름 칸의 주소를 받는다 ----
e45:
        movzx ecx, byte ptr [r15 + r11]
        movzx r8d, byte ptr [r15 + r11 + 1]
        add r11, 2
        lea eax, [r8 - 칸손]
        cmp eax, 1
        ja 깨짐
        내
        dec r13
        mov rsi, [r15 + r13 * 8]
        lea rdi, [rbx + rbp * 8 + 구멍]
        끝
        칸메움
        내
        .byte 0xe8
        끝
        lea rax, [rip + 뼈물 + 표_손]
        mov edi, [rax + r8 * 8]
        jmp 상대32

# ---- 46 넘김: 이름에 든 글을 이제 다른 데서도 가리킨다. 주인표에서 지워 제자리에 잇지 못하게 한다 ----
e46:
        movzx ecx, byte ptr [r15 + r11]
        inc r11
        내
        lea eax, [rbp + 구멍]
        끝
        mov [r14 + r12 - 4], ecx
        내
        and eax, 주인수 - 1
        mov qword ptr [주인표 + rax * 8], 0
        끝
        ret

# ======== 마무리 ========

# 기계어 뒤에 줄표를 싣고 뼈의 표를 채운다
줄표싣기:
        mov rcx, [rip + 낳은줄수]
        shl rcx, 3
        lea rax, [r12 + rcx]
        cmp rax, OUTMAX
        ja 너무큼
        mov qword ptr [r14 + HDR + 표_시작], BASE + HDR + 뼈길이
        lea rax, [r12 + BASE]
        mov [r14 + HDR + 표_줄표], rax
        add rax, rcx
        mov [r14 + HDR + 표_줄표끝], rax
        lea rsi, [rip + 낳은줄]
        lea rdi, [r14 + r12]
        add r12, rcx
        rep movsb
        ret

# 줄표 뒤, 글밑에 글칸을 싣는다
글칸싣기:
        mov r12, [rip + 글밑]
        sub r12, BASE
        mov rcx, [rip + 글쓴]
        lea rax, [r12 + rcx]
        cmp rax, OUTMAX
        ja 너무큼
        lea rsi, [rip + 글칸]
        lea rdi, [r14 + r12]
        add r12, rcx
        rep movsb
        ret

머리쓰기:
        lea rsi, [rip + 머리]
        mov rdi, r14
        mov ecx, HDR
        rep movsb
        mov [r14 + 64 + 32], r12        # 기계어 조각의 길이
        mov [r14 + 64 + 40], r12
        # 뼈의 앞 다섯 칸은 그대로, 그 뒤 세 칸은 줄표싣기가 이미 채웠다
        lea rsi, [rip + 뼈물]
        lea rdi, [r14 + HDR]
        mov ecx, 표_시작
        rep movsb
        lea rsi, [rip + 뼈물 + 표_손]
        lea rdi, [r14 + HDR + 표_손]
        mov ecx, 뼈길이 - 표_손
        rep movsb
        ret

        .balign 8
머리:
        .byte 0x7f, 'E', 'L', 'F', 2, 1, 1, 0
        .quad 0
        .word 2, 62                     # ET_EXEC, x86-64
        .long 1
        .quad BONES_VA + 표길이         # 뼈의 _start
        .quad 64, 0
        .long 0
        .word 64, 56, 1, 0, 0, 0
        # 기계어와 원문의 글: 읽기·실행. 빈 칸은 뼈가 시작할 때 얻는다
        .long 1, 5
        .quad 0, BASE, BASE, 0, 0, 0x1000
