.include "hdr.asm"

.section ".oam_actor" superfree
.accu 16
.index 16

; u16 oam_draw_actor(s16 x, s16 y, u16 attributes, const u8 *pieces,
;                    u16 piece_count, u16 object_count);
;
; Each piece stores X, flipped X + 16, Y, and a tile with the size in bit 0.
; Build the visible pieces directly in PVSnesLib's shadow OAM. The caller
; clears the high table before rebuilding and owns the previous sprite count.
oam_draw_actor:
    php
    phx
    phy

    lda 15,s                    ; pieces
    sta tcc__r0
    lda 17,s
    sta tcc__r0h
    lda 21,s
    asl a
    asl a
    tax                         ; low OAM byte offset
    lda 19,s                    ; end of piece data in Y
    asl a
    asl a
    sta tcc__r1
    bne +
        jmp @save_count
    +
    lda 9,s                     ; base X
    sta tcc__r2
    lda 13,s                    ; attributes in high byte, including page bit
    sta tcc__r4h
    bit #$4000
    beq @start
    lda tcc__r2
    sec
    sbc #16
    sta tcc__r2

@start:
    ldy #0
@piece:
    cpx #512
    bcc +
        jmp @save_count
    +

    lda [tcc__r0],y
    bit tcc__r4h
    bvc +
        xba
    +
    and #$00ff
    clc
    adc tcc__r2
    sta tcc__r3                 ; absolute X

    iny
    iny
    lda [tcc__r0],y
    sta tcc__r4                 ; tile and Y
    iny
    iny
    and #$00ff
    clc
    adc 11,s
    sta tcc__r5                 ; absolute Y

    lda tcc__r4
    bit #$0100
    beq @small
    lda #$ffe0                  ; -32
    bra @clip
@small:
    lda #$fff0                  ; -16
@clip:
    sta tcc__r5h
    lda tcc__r3
    bmi +
        cmp #256
        bcs @next
        bra ++
    +
        cmp tcc__r5h
        bcc @next
        beq @next
    ++
    lda tcc__r5
    bmi +
        cmp #224
        bcs @next
        bra ++
    +
        cmp tcc__r5h
        bcc @next
        beq @next
    ++

    xba
    and #$ff00
    sta tcc__r5
    lda tcc__r3
    and #$00ff
    ora tcc__r5
    sta.l oamMemory,x
    lda tcc__r4
    xba
    and #$00fe
    ora tcc__r4h
    sta.l oamMemory+2,x

    ; The high table packs X bit 8 and size for each group of four objects.
    lda tcc__r3
    and #$0100
    sta tcc__r5
    lda tcc__r4
    and #$0100
    asl a
    ora tcc__r5
    beq @advance
    xba
    sta tcc__r5
    phx
    txa
    and #12
    ora tcc__r5
    tax
    lda.l @high_bits,x
    and #$00ff
    sta tcc__r5
    pla
    pha
    lsr a
    lsr a
    lsr a
    lsr a
    tax
    sep #$20
    .accu 8
    lda.l oamMemory+512,x
    ora tcc__r5
    sta.l oamMemory+512,x
    rep #$20
    .accu 16
    plx
@advance:
    inx
    inx
    inx
    inx
@next:
    cpy tcc__r1
    beq @save_count
    jmp @piece

@save_count:
    txa
    lsr a
    lsr a
    sta tcc__r0
    ply
    plx
    plp
    rtl

@high_bits:
    .db 0, 1, 2, 3
    .db 0, 4, 8, 12
    .db 0, 16, 32, 48
    .db 0, 64, 128, 192
.ends
