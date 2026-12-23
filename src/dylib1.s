@ Replacement for Apple's dylib1.o (armv6): position-independent lazy-binding glue.
.text
.arm
.private_extern dyld_stub_binding_helper
.align 2
dyld_stub_binding_helper:
    str ip, [sp, #-4]!
    ldr ip, Lmh
L1: add ip, pc, ip
    ldr ip, [ip]
    str ip, [sp, #-4]!
    ldr ip, Lbinder
L2: add ip, pc, ip
    ldr pc, [ip]
Lmh:     .long dyld_mh - (L1 + 8)
Lbinder: .long dyld_binder - (L2 + 8)

.section __DATA,__dyld
.align 2
.no_dead_strip dyld_binder
dyld_binder:
    .long 0
    .long 0

.data
.align 2
.no_dead_strip dyld_mh
dyld_mh: .long ___dso_handle     @ rebased by dyld
