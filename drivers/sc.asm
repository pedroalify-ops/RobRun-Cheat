


























OPTION CASEMAP:NONE

.code
public sc_start
public sc_cfg

sc_start:
    push    rbx
    push    rbp
    push    rsi
    push    rdi
    push    r12
    push    r13
    push    r14
    push    r15
    sub     rsp, 48h
    cld

    lea     r15, [sc_cfg]
    mov     eax, dword ptr [r15+8]
    mov     r12, r15
    sub     r12, rax                 

    
    
    
    
    mov     rax, r12
    mov     ecx, dword ptr [r15+0ch]
    add     rax, rcx
    mov     ecx, dword ptr [r15+2ch]
    mov     edx, dword ptr [r15+28h]
    mov     r8d, 314b5252h
    call    rax
    test    rax, rax
    jz      sc_fail
    mov     r13, rax                 

    
    mov     rax, r12
    mov     ecx, dword ptr [r15+1ch]
    add     rax, rcx
    call    rax
    mov     rbx, rax                 

    mov     rax, r12
    mov     ecx, dword ptr [r15+20h]
    add     rax, rcx
    mov     rcx, rbx
    mov     rdx, qword ptr [r15]
    mov     r8, rbx
    mov     r9, r13
    mov     r10d, dword ptr [r15+28h]
    mov     qword ptr [rsp+20h], r10
    mov     qword ptr [rsp+28h], 0
    lea     r10, [rsp+38h]
    mov     qword ptr [rsp+30h], r10
    call    rax
    test    eax, eax
    js      sc_status

    
    mov     eax, dword ptr [r13+3ch]
    lea     rbx, [r13+rax]           
    mov     r14, r13
    sub     r14, qword ptr [rbx+30h] 
    test    r14, r14
    jz      sc_iat
    mov     r8d, dword ptr [rbx+0b0h]
    mov     r9d, dword ptr [rbx+0b4h]
    test    r8d, r8d
    jz      sc_iat
    test    r9d, r9d
    jz      sc_iat
    add     r8, r13
    add     r9, r8

sc_reloc_block:
    cmp     r8, r9
    jae     sc_iat
    mov     r10d, dword ptr [r8]
    mov     ebp, dword ptr [r8+4]
    test    ebp, ebp
    jz      sc_iat
    lea     rdi, [r8+rbp]
    lea     r11, [r8+8]

sc_reloc_entry:
    cmp     r11, rdi
    jae     sc_reloc_next
    movzx   edx, word ptr [r11]
    add     r11, 2
    mov     eax, edx
    shr     eax, 12
    cmp     eax, 0ah
    jne     sc_reloc_entry
    and     edx, 0fffh
    add     edx, r10d
    lea     rax, [r13+rdx]
    add     qword ptr [rax], r14
    jmp     sc_reloc_entry

sc_reloc_next:
    mov     r8, rdi
    jmp     sc_reloc_block

sc_iat:
    mov     esi, dword ptr [r15+14h] 
    add     rsi, r13                 
    mov     ecx, dword ptr [rsi]
    add     rsi, 8
    test    ecx, ecx
    jz      sc_call

sc_iat_loop:
    mov     eax, dword ptr [rsi]
    add     rax, r13
    mov     edx, dword ptr [rsi+4]
    add     rdx, r12
    mov     qword ptr [rax], rdx
    add     rsi, 8
    dec     ecx
    jnz     sc_iat_loop

sc_call:
    mov     rax, r12
    mov     ecx, dword ptr [r15+10h]
    add     rax, rcx                 
    xor     ecx, ecx
    mov     edx, dword ptr [r15+18h]
    add     rdx, r13                 
    call    rax
    jmp     sc_status

sc_fail:
    mov     eax, 0c000009ah          

sc_status:
    add     rsp, 48h
    pop     r15
    pop     r14
    pop     r13
    pop     r12
    pop     rdi
    pop     rsi
    pop     rbp
    pop     rbx
    ret

align 8
sc_cfg:
    dq      1122334455667788h
    dd      0, 0, 0, 0, 0, 0, 0, 0
    dq      0

end
