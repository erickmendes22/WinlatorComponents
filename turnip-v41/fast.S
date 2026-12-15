// R8 A7xx and A8xx templates have identical plain encodings. Enter with
// x19=payload, w20=count (>0), x21=destination, x22=entry+32.
// Scope: only the plain loop. R8 supplies the prologue, epilogue,
// descriptor pool, synchronization and all storage/unknown handling.
.text
.macro plain name, generic, done, storage, encode
.p2align 5
.global \name
\name:
    movi v4.2d, #0
1:
    ldur w8, [x22, #-24]
    ldur w1, [x22, #-32]
    ldr x9, [x22], #56
    add x2, x21, x8, lsl #2
    add x3, x19, x9
    cmp w1, #6
    b.eq 6f
    cmp w1, #2
    b.eq 2f
    cmp w1, #3
    b.eq 3f
    cbnz w1, 9f
    ldr x8, [x3]
    ldur q0, [x8, #120]
    stp q0, q4, [x2]
    stp q4, q4, [x2, #32]
    b 8f
2:
    cbz x3, 7f
    ldr x8, [x3, #8]
    cbz x8, 7f
    add x8, x8, #212
    b 4f
3:
    cbz x3, 7f
    ldr x8, [x3, #8]
    cbz x8, 7f
    add x8, x8, #276
4:
    ldp q0,q1,[x8]
    ldp q2,q3,[x8,#32]
    stp q0,q1,[x2]
    stp q2,q3,[x2,#32]
    b 8f
6:
    ldr x8, [x3]
    cbz x8, 7f
    ldp x10,x9,[x3,#8]
    cmn x9,#1
    b.ne 5f
    ldr x9,[x8,#72]
    sub x9,x9,x10
5:
    ldr x8,[x8,#96]
    adds x8,x8,x10
    b.eq 7f
    lsl w9,w9,#13
    add w9,w9,#30,lsl #12
    and w9,w9,#0xfffe0000
    ubfx x10,x8,#32,#17
    orr w9,w10,w9
    stp w8,w9,[x2]
    str xzr,[x2,#8]
    str q4,[x2,#16]
    stp q4,q4,[x2,#32]
    b 8f
7:
    stp q4,q4,[x2]
    stp q4,q4,[x2,#32]
8:
    subs x20,x20,#1
    b.ne 1b
    b \done
9:
    cmp w1, #7
    b.ne 10f
    // Use the original generation-specific storage writer. Its input is
    // the same scratch record the dedicated storage loop uses at sp+40.
    ldr x8,[x3]
    mov x9,xzr
    cbz x8,12f
    ldp x9,x10,[x3,#8]
    cmn x10,#1
    b.ne 11f
    ldr x10,[x8,#72]
    sub x10,x10,x9
11:
    ldr x11,[x8,#96]
    mov w8,w10
    add x9,x11,x9
12:
    ldr x0,[sp,#32]
    // Single-format SSBO, non-null address. Bypass the scratch record
    // only when the original writer calls the format-13 encoder once.
    cbz x9,13f
    ldr x10,[x0,#6824]
    ldr x11,[x10,#8416]
    ldrb w12,[x11,#612]
    ldrb w13,[x11,#753]
    orr w12,w12,w13
    cbnz w12,13f
    ldr w4,[x10,#7400]
    mov x0,x2
    mov w1,#13
    mov x2,x9
    mov w3,w8
    ubfx w4,w4,#1,#1
    bl \encode
    movi v4.2d,#0
    b 8b
13:
    mov x1,x2
    add x2,sp,#40
    str wzr,[sp,#40]
    stp xzr,x9,[sp,#48]
    str x8,[sp,#64]
    str wzr,[sp,#72]
    bl \storage
    movi v4.2d,#0
    b 8b
10:
    add x8,sp,#32
    str x8,[sp,#40]
    add x0,sp,#40
    bl \generic
    movi v4.2d,#0
    b 8b
.endm
plain plain7, fallback7, done7, store7, encode7
plain plain8, fallback8, done8, store8, encode8
