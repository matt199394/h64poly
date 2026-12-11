; h64poly.s - IRQ a 50Hz con routine sonore stile Rob Hubbard
; per tastiera Wersiboard Music 64 (CMK49), SOLO polifonia a 3 voci.
;
; Compilare con il .cfg di DEFAULT di cc65 (nessun -C custom):
;   ca65 -t c64 -o h64poly.o h64poly.s
;   cl65 -t c64 -O hubbard64poly.c h64poly.o -o hubbard64poly.prg
;
; Differenze rispetto a mk49-asm8.s / hubbardPoly_asm.s:
;  - solo segmenti standard CODE/RODATA/DATA/BSS (niente TITLE/...
;    niente .incbin): la GUI e' disegnata dal C da zero in PETSCII.
;  - nessun riferimento al secondo SID: solo $D400.
;  - SoundWork Hubbard per-voce (v_note[]), come da hubbardMusicPlayRoutines:
;    release via gate, vibrato (diff nota+1, osc 01233210), pulsework con
;    rimbalzo $08xx/$0Exx, portamento up/down, drums (noise ai primi VBL +
;    slide hi), skydive ogni 2 VBL, arpeggio di ottava con counter&1,
;    filterMod del cutoff-hi. FX master dal bit3 di i_fx[0].

.export _hubbard_irq
.export _SETHUBBARDIRQ
.export _STOPHUBBARD
.export _inithubbard

;--- stato per-voce (ghost register, come savefreq/lo di Hubbard) ---
.export _v_regindex
.export _v_freqlo, _v_freqhi
.export _v_pulselo, _v_pulsehi
.export _v_waveform
.export _v_note, _v_active, _v_drums
;--- parametri strumento Hubbard (8 byte, per voce) ---
.export _i_pulselo, _i_pulsehi, _i_waveform, _i_ad, _i_sr
.export _i_vibratospeed, _i_pulsespeed, _i_portamento, _i_fx
;--- globali filtro / trasposizione ---
.export _filterVolume, _filterCatOffLow, _filterCatOffHi
.export _resonance, _transpose, _filterMod, _octavePoly
.export _filterSweep

.segment "CODE"

;====================================================================
; IRQ Hubbard a ~50Hz: SoundWork su 3 voci + colorwash + KERNAL
;====================================================================
_hubbard_irq:
        asl $d019            ; ack raster
        inc counter
        jsr hubbard_soundwork
        jsr colorWash
        jmp $ea31

_SETHUBBARDIRQ:
        sei
        lda #$7f
        sta $dc0d
        sta $dd0d
        lda $dc0d
        lda $dd0d
        ldx #<_hubbard_irq
        ldy #>_hubbard_irq
        stx $0314
        sty $0315
        lda #$40             ; raster stabile a meta' schermo
        sta $d012
        lda #$1b
        sta $d011
        lda #$01
        sta $d01a
        cli
        rts

_STOPHUBBARD:
        sei
        lda #$81
        sta $dc0d
        sta $dd0d
        lda #$00
        sta $d019
        sta $d01a
        lda #$31
        sta $0314
        lda #$ea
        sta $0315
        lda #0
        ldy #25
:       sta $d400-1,y
        dey
        bne :-
        cli
        rts

;====================================================================
; init: parametri strumento nei ghost, gate spenti, filtro/volume
;====================================================================
_inithubbard:
        ldx #2
        lda #0
        sta counter
        sta pulsedir2
:       lda _i_pulselo,x
        sta _v_pulselo,x
        lda _i_pulsehi,x
        sta _v_pulsehi,x
        lda _i_waveform,x
        and #$fe             ; gate spento all'avvio
        sta _v_waveform,x
        ldy _v_regindex,x
        lda _v_pulselo,x
        sta $d402,y
        lda _v_pulsehi,x
        sta $d403,y
        lda _v_waveform,x
        sta $d404,y
        lda _i_ad,x
        sta $d405,y
        lda _i_sr,x
        sta $d406,y
        lda #0
        sta _v_note,x
        sta _v_active,x
        sta _v_drums,x
        sta pulsedir,x
        lda _filterCatOffHi
        sta _filterSweep,x    ; ogni sweep riparte dalla base
        lda #0
        sta _fdir,x
        dex
        bpl :-
        lda _filterCatOffLow
        sta $d415
        lda _filterCatOffHi
        sta $d416
        sta _filterShown
        lda _resonance
        sta $d417
        lda _filterVolume
        sta $d418
        rts

;====================================================================
; SoundWork Hubbard su 3 voci + filtro globale
;====================================================================
hubbard_soundwork:
        ldx #2
@loop:   ldy _v_regindex,x
        sty tmpregofst
        lda _v_active,x
        beq @next            ; voce libera: nessun effetto
        jsr vibrato_h
        jsr pulsework_h
        jsr portamento_h
        jsr drums_h
        jsr skydive_h
        jsr octarp_h
@next:   dex
        bpl @loop
        jsr filterModul_h
        rts

;--- indice nota 0..95 da raw Wersiboard + transpose + octave ----
; IN: X = voce. OUT: tmpIdx. Preserva X/Y.
calcNoteIdx:
        txa
        pha
        tya
        pha
        lda _v_note,x
        clc
        adc _transpose
        clc
        adc _octavePoly
:       cmp #96
        bcc :+
        sec
        sbc #12              ; wrap di ottava come Hubbard
        jmp :-
:       sta tmpIdx
        pla
        tay
        pla
        tax
        rts

;====================================================================
; vibrato Hubbard: diff = freq(idx+1)-freq(idx), shift di vibrdepth,
; oscillatore 0,1,2,3,3,2,1,0 da counter&7
;====================================================================
vibrato_h:
        lda _i_vibratospeed,x
        sta vibrdepth
        beq @exit
        lda counter
        and #7
        cmp #4
        bcc :+
        eor #7
:       sta oscilatval
        jsr calcNoteIdx
        lda tmpIdx
        cmp #95
        bcc :+
        lda #94              ; clamp per idx+1
        sta tmpIdx
:       ldy tmpIdx
        lda freqHi96+1,y
        sec
        sbc freqHi96,y
        sta tmpvdifhi
        lda freqLo96+1,y
        sec
        sbc freqLo96,y
        sta tmpvdiflo
        bcs :+
        dec tmpvdifhi
:       ldy vibrdepth
:       lsr tmpvdifhi
        ror tmpvdiflo
        dey
        bpl :-
        ldy tmpIdx
        lda freqLo96,y
        sta tmpvfrqlo
        lda freqHi96,y
        sta tmpvfrqhi
        ldy oscilatval
        beq @store
@add:   clc
        lda tmpvfrqlo
        adc tmpvdiflo
        sta tmpvfrqlo
        lda tmpvfrqhi
        adc tmpvdifhi
        sta tmpvfrqhi
        dey
        bne @add
@store: ldy tmpregofst
        lda tmpvfrqlo
        sta $d400,y          ; solo SID, il ghost resta la base
        lda tmpvfrqhi
        sta $d401,y
@exit:  rts

;====================================================================
; pulsework Hubbard: rimbalzo pulsewidth tra $08xx e $0Exx
;====================================================================
pulsework_h:
        lda _i_pulsespeed,x
        and #$7f
        sta pulsespeed
        beq @exit
        lda pulsedir,x
        bne @down
        lda pulsespeed
        clc
        adc _v_pulselo,x
        pha
        lda _v_pulsehi,x
        adc #$00
        and #$0f
        pha
        cmp #$0e
        bne @dump
        inc pulsedir,x
        jmp @dump
@down:  sec
        lda _v_pulselo,x
        sbc pulsespeed
        pha
        lda _v_pulsehi,x
        sbc #$00
        and #$0f
        pha
        cmp #$08
        bne @dump
        dec pulsedir,x
@dump:  ldy tmpregofst
        pla
        sta _v_pulsehi,x
        sta $d403,y
        pla
        sta _v_pulselo,x
        sta $d402,y
@exit:  rts

;====================================================================
; portamento Hubbard: somma/sottrai continuo (bit0 = direzione)
;====================================================================
portamento_h:
        lda _i_portamento,x
        beq @exit
        lsr
        sta tempstore
        lda _i_portamento,x
        and #$01
        beq @up
        sec
        lda _v_freqlo,x
        sbc tempstore
        sta _v_freqlo,x
        ldy tmpregofst
        sta $d400,y
        lda _v_freqhi,x
        sbc #$00
        sta _v_freqhi,x
        sta $d401,y
        rts
@up:    clc
        lda _v_freqlo,x
        adc tempstore
        sta _v_freqlo,x
        ldy tmpregofst
        sta $d400,y
        lda _v_freqhi,x
        adc #$00
        sta _v_freqhi,x
        sta $d401,y
@exit:  rts

;====================================================================
; drums Hubbard bit0: slide hi veloce + noise nei primi VBL
; (il C arma _v_drums = 6 al note-on)
;====================================================================
drums_h:
        lda _i_fx,x
        and #$01
        beq @exit
        lda _v_freqhi,x
        beq @exit
        ldy tmpregofst
        lda _v_drums,x
        beq @slide
        dec _v_drums,x
        lda #$81             ; noise + gate per l'attacco
        sta $d404,y
@slide: dec _v_freqhi,x
        lda _v_freqhi,x
        sta $d401,y
        lda _v_waveform,x
        ora #$01
        sta $d404,y
@exit:  rts

;====================================================================
; skydive Hubbard bit1: portamento giu' ogni 2 VBL
;====================================================================
skydive_h:
        lda _i_fx,x
        and #$02
        beq @exit
        lda counter
        and #$01
        beq @exit
        lda _v_freqhi,x
        beq @exit
        dec _v_freqhi,x
        ldy tmpregofst
        sta $d401,y
@exit:  rts

;====================================================================
; arpeggio di ottava Hubbard bit2: nota / nota+12 a 25Hz
;====================================================================
octarp_h:
        lda _i_fx,x
        and #$04
        beq @exit
        jsr calcNoteIdx
        lda counter
        and #$01
        beq @even
        lda tmpIdx
        clc
        adc #12
:       cmp #96
        bcc :+
        sec
        sbc #12
        jmp :-
:       sta tmpIdx
@even:  ldy tmpIdx
        lda freqLo96,y
        ldy tmpregofst
        sta $d400,y
        ldy tmpIdx
        lda freqHi96,y
        ldy tmpregofst
        sta $d401,y
@exit:  rts

;====================================================================
; filterModul bit3: ogni voce con 08 spazza ($08..$EF) con posizione e
; direzione proprie; $D416 (unico cutoff del SID) = media delle voci
; attive con F. bit4 ($10) o bit5 ($20) = saw invece di triangolo
; (wrap brusco, snap preservato); bit5 = saw discendente.
; Nessuna voce con F -> base. Uscita smorzata (slew $20/frame):
; niente click quando voci entrano/escono o si torna alla base;
; i wrap saw restano netti. Triangolo con clamp: niente overshoot.
;====================================================================
filterModul_h:
        lda #0
        sta tmpSumLo
        sta tmpSumHi
        sta tmpCnt
        sta sawSnap
        ldx #2
@loop:   lda _i_fx,x
        and #$38            ; 08/10/20 = filtro on (forma = bit 4-5)
        bne @fxOn
        jmp @next
@fxOn:  lda _v_active,x
        bne @proc
        jmp @next
@proc:  lda _i_fx,x
        and #$30            ; $10 o $20 = saw (bit5 = direzione)
        bne @saw
        lda _filterMod
        sta pulsespeed2
        lda _fdir,x
        bne @tdown
        lda pulsespeed2
        clc
        adc _filterSweep,x
        bcs @ctop
        cmp #$ef
        bcc @have
@ctop:  lda #$ef
        inc _fdir,x
        jmp @have
@tdown: lda _filterSweep,x
        sec
        sbc pulsespeed2
        bcc @cbot
        cmp #$08
        bcs @have
@cbot:  lda #$08
        dec _fdir,x
        jmp @have
@saw:   lda _i_fx,x
        and #$20
        bne @sdown
        lda _filterMod
        clc
        adc _filterSweep,x
        bcs @swrapUp
        cmp #$ef
        bcc @have
@swrapUp:
        lda #$08
        inc sawSnap
        jmp @have
@sdown: lda _filterSweep,x
        sec
        sbc _filterMod
        bcc @swrapDn
        cmp #$08
        bcs @have
@swrapDn:
        lda #$ef
        inc sawSnap
        jmp @have
@have:  sta _filterSweep,x
        clc
        adc tmpSumLo
        sta tmpSumLo
        lda #$00
        adc tmpSumHi
        sta tmpSumHi
        inc tmpCnt
@next:  dex
        bmi @done
        jmp @loop
@done:
        lda tmpCnt
        beq @base
        cmp #1
        beq @one
        cmp #2
        beq @two
        lda #0              ; tre voci: media = somma/3
        sta tmpDiv
:       lda tmpSumLo
        sec
        sbc #3
        sta tmpSumLo
        lda tmpSumHi
        sbc #0
        sta tmpSumHi
        bcc @avg
        inc tmpDiv
        jmp :-
@avg:   lda tmpDiv
        jmp @mix
@one:   lda tmpSumLo
        jmp @mix
@two:   lsr tmpSumHi
        ror tmpSumLo
        lda tmpSumLo
        jmp @mix
@base:  lda _filterCatOffHi
@mix:   sta tmpTgt
        lda sawSnap
        bne @snap
        lda _filterShown    ; slew $20/frame verso il target
        cmp tmpTgt
        beq @exit
        bcc @up
        sec                 ; shown > target: scendi
        sbc tmpTgt
        cmp #$20
        bcc @reach
        lda _filterShown
        sec
        sbc #$20
        jmp @write
@up:    lda tmpTgt          ; shown < target: sali
        sec
        sbc _filterShown
        cmp #$20
        bcc @reach
        lda _filterShown
        clc
        adc #$20
        jmp @write
@reach: lda tmpTgt
        jmp @write
@snap:  lda tmpTgt          ; wrap saw: scatto netto preservato
@write: sta _filterShown
        sta $d416
@exit:  rts

;====================================================================
; piccola animazione: cambia 4 colori in riga 0 (prova che IRQ gira)
;====================================================================
colorWash:
        lda colourDelay
        cmp #6
        beq :+
        inc colourDelay
        rts
:       lda #0
        sta colourDelay
        ldx colourIndex
        lda colour,x
        sta $d800+36
        sta $d800+37
        sta $d800+38
        sta $d800+39
        inx
        cpx #7
        beq :+
        inc colourIndex
        rts
:       ldx #0
        stx colourIndex
        rts

.segment "RODATA"
;--- tabelle frequenze PAL, 96 note (C-1..B-8) ---
freqLo96:
 .byte $17,$27,$39,$4b,$5f,$74,$8a,$a1,$ba,$d4,$f0,$0e
 .byte $2d,$4e,$71,$96,$be,$e8,$14,$43,$74,$a9,$e1,$1c
 .byte $5a,$9c,$e2,$2d,$7c,$cf,$28,$85,$e8,$52,$c1,$37
 .byte $b4,$39,$c5,$5a,$f7,$9e,$4f,$0a,$d1,$a3,$82,$6e
 .byte $68,$71,$8a,$b3,$ee,$3c,$9e,$15,$a2,$46,$04,$dc
 .byte $d0,$e2,$14,$67,$dd,$79,$3c,$29,$44,$8d,$08,$b8
 .byte $a1,$c5,$28,$cd,$ba,$f1,$78,$53,$87,$1a,$10,$71
 .byte $42,$89,$4f,$9b,$74,$e2,$f0,$a6,$0e,$33,$20,$ff
freqHi96:
 .byte $01,$01,$01,$01,$01,$01,$01,$01,$01,$01,$01,$02
 .byte $02,$02,$02,$02,$02,$02,$03,$03,$03,$03,$03,$04
 .byte $04,$04,$04,$05,$05,$05,$06,$06,$06,$07,$07,$08
 .byte $08,$09,$09,$0a,$0a,$0b,$0c,$0d,$0d,$0e,$0f,$10
 .byte $11,$12,$13,$14,$15,$17,$18,$1a,$1b,$1d,$1f,$20
 .byte $22,$24,$27,$29,$2b,$2e,$31,$34,$37,$3a,$3e,$41
 .byte $45,$49,$4e,$52,$57,$5c,$62,$68,$6e,$75,$7c,$83
 .byte $8b,$93,$9c,$a5,$af,$b9,$c4,$d0,$dd,$ea,$f8,$ff

colour:      .byte 2,5,3,7,1,6,4

.segment "DATA"
;--- stato e parametri (inizializzati, il C li cambia dal vivo) ---
_v_regindex:     .byte 0, 7, 14
_v_freqlo:       .byte 0, 0, 0
_v_freqhi:       .byte 0, 0, 0
_v_pulselo:      .byte 0, 0, 0
_v_pulsehi:      .byte 0, 0, 0
_v_waveform:     .byte 0, 0, 0
_v_note:         .byte 0, 0, 0
_v_active:       .byte 0, 0, 0
_v_drums:        .byte 0, 0, 0
_i_pulselo:      .byte $00,$00,$00
_i_pulsehi:      .byte $04,$04,$04
_i_waveform:     .byte $41,$41,$41
_i_ad:           .byte $0a,$0a,$0a
_i_sr:           .byte $0a,$0a,$0a
_i_vibratospeed: .byte $00,$00,$00
_i_pulsespeed:   .byte $00,$00,$00
_i_portamento:   .byte $00,$00,$00
_i_fx:           .byte $00,$00,$00
_filterVolume:   .byte $0f
_filterCatOffLow:.byte $00
_filterCatOffHi: .byte $00
_resonance:      .byte $00
_transpose:      .byte 12
_filterMod:      .byte $02
_octavePoly:     .byte 24
_filterSweep:     .byte $00,$00,$00

.segment "BSS"
counter:         .res 1
pulsedir:        .res 3
pulsedir2:       .res 1
_fdir:           .res 3
tmpSumLo:        .res 1
tmpSumHi:        .res 1
tmpCnt:          .res 1
tmpDiv:          .res 1
sawSnap:         .res 1
tmpTgt:          .res 1
_filterShown:    .res 1
colourIndex:     .res 1
colourDelay:     .res 1
tmpregofst:      .res 1
tmpIdx:          .res 1
tempstore:       .res 1
vibrdepth:       .res 1
pulsespeed:      .res 1
pulsespeed2:     .res 1
tmpvdiflo:       .res 1
tmpvdifhi:       .res 1
tmpvfrqlo:       .res 1
tmpvfrqhi:       .res 1
oscilatval:      .res 1
