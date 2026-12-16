# h64poly — piano polifonico Wersiboard per Commodore 64

Sintetizzatore/editor polifonico a **3 voci** per Commodore 64 con tastiera
**Wersiboard Music 64 / CMK49** (`$DF00-$DF06`, 49 tasti), scritto in C
(cc65) e assembly (ca65). Usa il **`.cfg` di default di cc65** (nessuna
configurazione custom del linker) e una GUI interamente disegnata in codice.

![Screenshot di h64poly](screenshoot.png)

Il motore sonoro implementa le **routine di Rob Hubbard** (vibrato con
differenza nota+1 e oscillatore `01233210`, pulsework con rimbalzo
`$08xx/$0Exx`, portamento up/down, drums con noise d’attacco, skydive,
arpeggio d’ottava, filter-mod del cutoff) elaborate ogni frame a 50 Hz.

## File

| File | Ruolo |
|---|---|
| `hubbard64poly.c` | programma C: UI, allocator polifonico, editor SID dal vivo |
| `h64poly.s` | IRQ raster 50 Hz + SoundWork Hubbard (segmenti standard `CODE`/`RODATA`/`DATA`/`BSS`) |
| `hubbard64poly.prg` | binario pronto (copialo su SD come `h64poly.prg`) |
| `Makefile` | build con il solo `make poly` (o `make`) |

## Requisiti

- [cc65](https://cc65.github.io/) (`cl65`, `ca65`) — es. `sudo apt install cc65`

## Compilazione

```sh
make          # produce hubbard64poly.prg
make clean
```

Niente exomizer: il PRG ha già lo stub BASIC e parte con `LOAD"H64POLY",8,1` + `RUN`.

## Uso

- Al menu: `p` = suona+modifica dal vivo · `r` = scelta preset ·
  `h` = aiuto · `x` = esci al BASIC.
- In play si suona la Wersiboard (`SPACE` = esci al menu).
- **Cursore** = muovi campo · **destra/sinistra** = voce 1-3 ·
  **RETURN** = modifica esadecimale · **F1/F7** = preset precedente/successivo
  *(funzionano anche dentro l’editor)*.
- Il campo evidenziato in reverse è quello selezionato. La riga
  `irq:` mostra i 4 byte di color-RAM animati dall’IRQ (prova di vita),
  i blocchi in alto a destra sono l’“heartbeat”.

## Preset (37, fedeli a `mk49b3.c`)

`0-24` = `instrumentMono` (`M00`…`M24`), `25-36` = `instrumentPoly`
(honkytonk, guitar, stage piano, harp, xylophone, tubular bell, viola,
flute, organ mellow, synthi mellow/bright). Ogni preset imposta PW,
CTRL (wave+gate), AD/SR, vibrato, pulse-speed, FX, portamento,
volume+modalità filtro (`$D418`), risonanza+instradamento (`$D417`),
cutoff e velocità filter-mod.

## FX (bit del byte effetti, per voce)

| Bit | Effetto |
|---|---|
| `01` | drums (noise + slide veloce) |
| `02` | skydive (portamento giù ogni 2 frame) |
| `04` | arpeggio d’ottava |
| `08` | filterMod (sweep del cutoff; `10` = saw su, `20`/`30` = saw giù) |

Il cutoff `$D416` è unico per il SID: è la media delle voci attive con
`08` (o saw); senza voci attive torna alla base. L’uscita è smorzata
(slew) per evitare click quando le voci entrano/escono dal mix.

## Note tecniche

- Mappa SID: `$D400/401` freq · `$D402/403` PW · `$D404` CTRL
  (bit0 gate, bit1 sync, bit2 ring, bit3 test, bit4 tri, bit5 saw,
  bit6 quadra, bit7 noise) · `$D405/406` AD/SR · voci a +7/+14 ·
  `$D415/416` cutoff · `$D417` risonanza+abilitazioni ·
  `$D418` volume+LP/BP/HP.
- I flag `T/S/Q/N` mostrano la forma d’onda, `Y` = sync, `R` = ring;
  in polifonia sync/ring legano ogni voce a quella sotto (cluster metallici).
- Tastiera `$DF00-$DF06`: bit `0` = tasto premuto; allocator round-robin
  con furto della voce più vecchia.
