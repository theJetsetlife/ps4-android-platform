/*
 * ps4-kexec - a kexec() implementation for Orbis OS / FreeBSD
 *
 * Copyright (C) 2015-2016 shuffle2 <godisgovernment@gmail.com>
 * Copyright (C) 2015-2016 Hector Martin "marcan" <marcan@marcan.st>
 *
 * This code is licensed to you under the 2-clause BSD license. See the LICENSE
 * file for more information.
 */

.intel_syntax noprefix

.text

#void jmp_to_linux(
#    uintptr_t copy_list,       rdi  (src, dst, len; len 0 ends)
#    uintptr_t bootargs,        rsi
#    uintptr_t new_cr3,         rdx
#    uintptr_t gdt_ptr          rcx
#    uintptr_t kernel_dest      r8
#);
.globl jmp_to_linux
jmp_to_linux:
    # switch to new gdt + data segments
    cli
    lgdt [rcx]
    #xor eax, eax
    mov eax, 0x18
    mov ds, eax
    mov ss, eax
    mov es, eax
    mov fs, eax
    mov gs, eax

    # switch to our own page tables (in low mem)
    mov cr3, rdx

    # now we're on our own page tables, so we can obliterate the rest of memory

    # join the pieces. plan_linux() checked that no copy overwrites a source.
    mov r12, rdi                    # list
    mov r13, rsi                    # bootargs
    mov r14, r8                     # where startup_32 goes
    cld
1:
    mov rcx, [r12 + 16]
    test rcx, rcx
    jz 2f
    mov rsi, [r12]
    mov rdi, [r12 + 8]
    rep movsb
    add r12, 24
    jmp 1b
2:

    # make a tiny stack - we just need it for the lretq.
    # what we jump to will not use this stack
    lea rsp, [rip + jmp_to_linux_end + 0x200]
    and rsp, -0x10
    #push 0                          # retaddr
    push 0x10                       # cs = GDT[2]
    add r14, 0x200                  # startup_64
    push r14                        # rip
    mov rsi, r13                    # bootargs
    lretq
jmp_to_linux_end:

.data

.globl jmp_to_linux_size
jmp_to_linux_size: .quad jmp_to_linux_end - jmp_to_linux

.att_syntax prefix
