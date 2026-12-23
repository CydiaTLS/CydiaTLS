@ Replacement for Apple's crt1.o (armv6, iOS 1-4): process entry, the variables
@ dyld and libSystem look up in the main program, and the classic lazy-binding glue.
.text
.arm
.globl start
.align 2
start:
    ldr r0, [sp]
    add r1, sp, #4
    add r2, r1, r0, lsl #2
    add r2, r2, #4
    ldr r3, Largc
    str r0, [r3]
    ldr r3, Largv
    str r1, [r3]
    ldr r3, Lenv
    str r2, [r3]
    bic sp, sp, #7
    bl _main
    bl _exit
Largc: .long _NXArgc
Largv: .long _NXArgv
Lenv:  .long _environ

@ Entered with ip = address of the lazy pointer; dyld wants it and our header on the stack.
.private_extern dyld_stub_binding_helper
.align 2
dyld_stub_binding_helper:
    str ip, [sp, #-4]!
    ldr ip, Lmh
    str ip, [sp, #-4]!
    ldr ip, Lbinder
    ldr pc, [ip]
Lmh:     .long __mh_execute_header
Lbinder: .long dyld_binder

.section __DATA,__dyld
.align 2
.no_dead_strip dyld_binder
dyld_binder:
    .long 0                     @ dyld stores its lazy binder here
    .long 0                     @ and its function lookup here
    .long __mh_execute_header, _NXArgc, _NXArgv, _environ, ___progname
.section __DATA,__program_vars
.align 2
.no_dead_strip program_vars
program_vars:
    .long __mh_execute_header, _NXArgc, _NXArgv, _environ, ___progname

.data
.align 2
.globl _NXArgc
.globl _NXArgv
.globl _environ
.globl ___progname
_NXArgc:     .long 0
_NXArgv:     .long 0
_environ:    .long 0
___progname: .long Lname
Lname:       .asciz "cydiatls"
