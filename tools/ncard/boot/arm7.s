@ SPDX-License-Identifier: GPL-3.0-or-later
.arm
.global start
start:
    mov r0,#0
    ldr r1,=0x04000208
    str r0,[r1]
    str r0,[r1,#8]
    ldr r1,=0x027ffe60
    ldr r2,=0x1918027e
wait:
    ldr r3,[r1]
    cmp r2,r3
    eorne r3,r3,#0x08000000
    cmpne r2,r3
    bne wait
    ldr r3,[r1,#-0x2c]
    bx r3
