# "Boot To Match Superstars": runs every frame (C0). While Boot To Match stages its match, it gives each
# starred player what the lineup menu gives (transferStatsToInMemRoster): the flag and the boosted stats.
# Every value is written from the stock row, so it can repeat each frame like the rest of the staging.
.set r0,0; .set r1,1; .set r3,3; .set r4,4; .set r5,5; .set r6,6; .set r7,7; .set r8,8; .set r9,9
.set r10,10; .set r11,11; .set r12,12; .set r31,31
_start:
    stwu    r1,-128(r1)
    stmw    r3,8(r1)
    mflr    r31
    lis     r4,0x802F
    lbz     r3,-0x3FE1(r4)          # 802EC01F tbm_bootPhase
    cmpwi   r3,1                    # TBM_PHASE_STAGED
    bne     end
    lis     r4,0x800F
    lhz     r3,-0x7884(r4)          # 800E877C loaded rel
    cmpwi   r3,5                    # game
    bne     end
    lis     r4,0x8089
    lbz     r3,0x2AB5(r4)           # 80892AB5 the match has started
    cmpwi   r3,0
    bne     end
    bl      table_end
table:
    .byte   0x28,0x29,0x2A,0x2B,0x2C,0x2F,0x30,0x00,0x01,0x02,0x03,0x04  # stats, in the order of the bonuses
    .byte   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0                           # per player: 1 = superstar
    .byte   0,0
table_end:
    mflr    r5
    li      r7,0                    # player: team * 9 + slot
player:
    addi    r6,r5,12
    lbzx    r3,r6,r7
    cmpwi   r3,0
    beq     next
    mulli   r8,r7,0xA0
    lis     r9,0x8035
    addi    r9,r9,0x3BE0            # inMemRoster
    add     r8,r8,r9
    lha     r9,0x24(r8)             # character
    cmplwi  r9,53
    bgt     next
    lis     r10,0x8036
    add     r10,r10,r9
    lbz     r3,0x1B20(r10)          # superstarUnlocked, the rule of the menu
    cmpwi   r3,0
    beq     next
    mulli   r9,r9,0xA0
    lis     r10,0x8035
    addi    r10,r10,-0x1660         # 8034E9A0 stock rows
    add     r9,r9,r10
    lis     r10,0x800F
    addi    r10,r10,-0x7911         # 800E86F0 superstarStatBonus, - 1 for lbzu
    addi    r11,r5,-1
    li      r3,12
    mtctr   r3
stat:
    lbzu    r12,1(r11)
    lbzu    r4,1(r10)
    lbzx    r3,r9,r12
    add     r3,r3,r4
    stbx    r3,r8,r12
    bdnz    stat
    addi    r9,r9,0x36              # the four stat bars
    addi    r8,r8,0x36
    li      r3,4
    mtctr   r3
bar:
    lbzu    r3,1(r9)
    addi    r3,r3,2
    cmpwi   r3,10
    ble     1f
    li      r3,10
1:  stbu    r3,1(r8)
    bdnz    bar
    lis     r9,0x8035
    add     r9,r9,r7
    li      r3,1
    stb     r3,0x323B(r9)           # charIsStarred
next:
    addi    r7,r7,1
    cmpwi   r7,18
    blt     player
end:
    mtlr    r31
    lmw     r3,8(r1)
    addi    r1,r1,128
    blr
