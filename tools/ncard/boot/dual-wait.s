@ Emulator experiment only. Ignore just bit 27 of the two known sync words.
@ Keep the relocated body and its literal pool within the stock 56 bytes.
.syntax unified
.arm
.cpu arm7tdmi
mov r0,#0
ldr r1,ime
str r0,[r1]
str r0,[r1,#8]
ldr r0,shared
ldr r1,expected
poll:
ldr r2,[r0]
bic r2,r2,#0x08000000
cmp r1,r2
bne poll
ldr pc,[r0,#-44]
ime: .word 0x04000208
shared: .word 0x027ffe60
expected: .word 0x1118027e
