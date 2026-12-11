/* hubbard64poly.c - Piano polifonico Wersiboard/CMK49 con routine Hubbard.
 *
 * COMPILAZIONE CON IL .cfg DI DEFAULT DI cc65 (nessun -C custom):
 *   cl65 -t c64 -O hubbard64poly.c hubbard64poly.s -o hubbard64poly.prg
 *
 * - SOLO polifonia a 3 voci su Wersiboard Music 64 ($DF00-$DF06,
 *   bit 0 = tasto premuto, 49 tasti). Niente modo Cynthcart/mono.
 * - GUI disegnata da zero in PETSCII (niente asset .bin, niente charset
 *   custom): 3 colonne voce + colonna filtro globale, cursore hardware,
 *   modifica esadecimale dal vivo mentre si suona.
 * - Tutti gli effetti Hubbard modificabili (vibrato, pulsework, portamento,
 *   drums bit0, skydive bit1, arpeggio bit2, filterMod bit3) + tutti i
 *   registri SID (PW, CTRL/wave/sync/ring, AD/SR, cutoff, risonanza,
 *   volume/filtri, transpose, octave).
 *
 * Mappa SID: $D400/401 freq | $D402/403 PW (12 bit) | $D404 CTRL:
 *  bit0 gate, bit1 sync, bit2 ring, bit3 test, bit4 tri, bit5 saw,
 *  bit6 quadra, bit7 noise | $D405 AD $D406 SR | voci a +7/+14 |
 *  $D415 cutoff-lo(3bit) $D416 cutoff-hi | $D417 risonanza(hi4)+
 *  abil.filtro (bit0 v1 bit1 v2 bit2 v3) | $D418 volume(lo4)+
 *  LP bit4 BP bit5 HP bit6.
 */

#include <stdio.h>
#include <string.h>
#include <conio.h>
#include <stdlib.h>
#include <cbm.h>
#include <peekpoke.h>

#define SI 0xD400
#define BOARD 0xDF00

/* --- simboli asm (hubbard64poly.s, segmenti standard) --- */
extern void SETHUBBARDIRQ(void);
extern void STOPHUBBARD(void);
extern void inithubbard(void);
extern char v_freqlo[], v_freqhi[];
extern char v_pulselo[], v_pulsehi[];
extern char v_waveform[];
extern char v_note[], v_active[], v_drums[];
extern char i_pulselo[], i_pulsehi[], i_waveform[];
extern char i_ad[], i_sr[];
extern char i_vibratospeed[], i_pulsespeed[];
extern char i_portamento[], i_fx[];
extern char filterVolume, filterCatOffLow, filterCatOffHi;
extern char resonance, transpose, filterMod, octavePoly, filterSweep[];

/* --- frequenze PAL, 96 note (C-1..B-8): 96 lo + 96 hi --- */
static const unsigned char freqLo96[96] = {
  0x17,0x27,0x39,0x4b,0x5f,0x74,0x8a,0xa1,0xba,0xd4,0xf0,0x0e,
  0x2d,0x4e,0x71,0x96,0xbe,0xe8,0x14,0x43,0x74,0xa9,0xe1,0x1c,
  0x5a,0x9c,0xe2,0x2d,0x7c,0xcf,0x28,0x85,0xe8,0x52,0xc1,0x37,
  0xb4,0x39,0xc5,0x5a,0xf7,0x9e,0x4f,0x0a,0xd1,0xa3,0x82,0x6e,
  0x68,0x71,0x8a,0xb3,0xee,0x3c,0x9e,0x15,0xa2,0x46,0x04,0xdc,
  0xd0,0xe2,0x14,0x67,0xdd,0x79,0x3c,0x29,0x44,0x8d,0x08,0xb8,
  0xa1,0xc5,0x28,0xcd,0xba,0xf1,0x78,0x53,0x87,0x1a,0x10,0x71,
  0x42,0x89,0x4f,0x9b,0x74,0xe2,0xf0,0xa6,0x0e,0x33,0x20,0xff };
static const unsigned char freqHi96[96] = {
  0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x02,
  0x02,0x02,0x02,0x02,0x02,0x02,0x03,0x03,0x03,0x03,0x03,0x04,
  0x04,0x04,0x04,0x05,0x05,0x05,0x06,0x06,0x06,0x07,0x07,0x08,
  0x08,0x09,0x09,0x0a,0x0a,0x0b,0x0c,0x0d,0x0d,0x0e,0x0f,0x10,
  0x11,0x12,0x13,0x14,0x15,0x17,0x18,0x1a,0x1b,0x1d,0x1f,0x20,
  0x22,0x24,0x27,0x29,0x2b,0x2e,0x31,0x34,0x37,0x3a,0x3e,0x41,
  0x45,0x49,0x4e,0x52,0x57,0x5c,0x62,0x68,0x6e,0x75,0x7c,0x83,
  0x8b,0x93,0x9c,0xa5,0xaf,0xb9,0xc4,0xd0,0xdd,0xea,0xf8,0xff };

/* --- preset Hubbard a 14 byte: PWlo PWhi CTRL AD SR VIB PWS FX VOL RES CUTlo CUThi FMOD TRANS --- */
/* valori fedeli a mk49b3.c: 0-24 = instrumentMono, 25-36 = instrumentPoly */
#define NPRESET 37
static const char presetHub[NPRESET][14] = {
  {0x00,0x04,0x41,0x0a,0x0a,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 0 M00 */
  {0x64,0x00,0x41,0x18,0xa3,0x4e,0x50,0x00,0x8f,0x00,0x00,0x00,0x00,0x18}, /* 1 M01 */
  {0x64,0x00,0x41,0x18,0xa3,0x20,0x20,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 2 M02 */
  {0x64,0x00,0x15,0x61,0xc8,0x20,0x20,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 3 M03 */
  {0x80,0x09,0x41,0x48,0x60,0x03,0x81,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 4 M04 */
  {0x00,0x08,0x81,0x02,0x08,0x00,0x00,0x01,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 5 M05 */
  {0xa0,0x02,0x41,0x09,0x80,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 6 M06 */
  {0x00,0x02,0x81,0x09,0x09,0x00,0x00,0x05,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 7 M07 */
  {0x00,0x08,0x41,0x08,0x50,0x02,0x00,0x04,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 8 M08 */
  {0x00,0x01,0x41,0x3f,0xc0,0x02,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 9 M09 */
  {0x00,0x08,0x41,0x04,0x40,0x02,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 10 M10 */
  {0x00,0x08,0x41,0x09,0x00,0x02,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 11 M11 */
  {0x00,0x09,0x41,0x09,0x70,0x02,0x5f,0x04,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 12 M12 */
  {0x00,0x09,0x41,0x4a,0x69,0x0a,0x40,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 13 M13 */
  {0x00,0x09,0x41,0x40,0x6f,0x00,0x81,0x02,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 14 M14 */
  {0x80,0x07,0x81,0x0a,0x0a,0x00,0x00,0x01,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 15 M15 */
  {0x00,0x00,0x21,0x58,0xa7,0x04,0x00,0x00,0x3f,0x91,0x01,0x0d,0x00,0x00}, /* 16 M16 */
  {0x00,0x08,0x41,0x90,0xf0,0x01,0xe8,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 17 M17 */
  {0x00,0x08,0x41,0x06,0x0a,0x00,0x00,0x01,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 18 M18 */
  {0x00,0x09,0x41,0x19,0x70,0x02,0xa8,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 19 M19 */
  {0x00,0x02,0x41,0x09,0x90,0x02,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 20 M20 */
  {0x00,0x00,0x11,0x0a,0xfa,0x00,0x00,0x04,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 21 M21 */
  {0x00,0x08,0x41,0x37,0x40,0x02,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x00}, /* 22 M22 */
  {0x00,0x08,0x11,0x07,0x70,0x02,0x00,0x08,0x0f,0x00,0x00,0x00,0x01,0x00}, /* 23 M23 */
  {0x78,0x00,0x41,0x07,0xc2,0x00,0x27,0x08,0x1f,0xf1,0x01,0x1e,0x02,0x00}, /* 24 M24 */
  {0x00,0x04,0x41,0x0a,0x0a,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 25 P00 */
  {0x00,0x0e,0x41,0x0a,0x05,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 26 P01 */
  {0x00,0x00,0x21,0x0B,0x06,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 27 P02 */
  {0x00,0x00,0x11,0x0C,0x06,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 28 P03 */
  {0x00,0x01,0x41,0x06,0x5B,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 29 P04 */
  {0x00,0x07,0x41,0x05,0x07,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 30 P05 */
  {0x00,0x00,0x11,0x0A,0x0A,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 31 P06 */
  {0x00,0x00,0x21,0x77,0xE5,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 32 P07 */
  {0x00,0x00,0x11,0x45,0xB2,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 33 P08 */
  {0x40,0x00,0x41,0x20,0xF4,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 34 P09 */
  {0x00,0x00,0x11,0xC0,0xFC,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 35 P10 */
  {0x00,0x01,0x41,0xC0,0xFC,0x00,0x00,0x00,0x0f,0x00,0x00,0x00,0x00,0x0C}, /* 36 P11 */
};
static const char *presetName[NPRESET] = {
  "M00","M01","M02","M03","M04","M05","M06","M07","M08","M09",
  "M10","M11","M12","M13","M14","M15","M16","M17","M18","M19",
  "M20","M21","M22","M23","M24",
  "honkytonk","honkytonk 2","guitar","stage piano","harp",
  "xylophone","tubular bell","viola","flute","organ mellow",
  "synthi mellow","synthi bright"
};

/* --- layout GUI (40x25, solo testo) --- */
static const char vx[3] = {1, 14, 27};   /* colonne voci */
#define R_AD 4
#define R_SR 5
#define R_CTRL 6
#define R_PW 7
#define R_PWS 8
#define R_VIB 9
#define R_PORT 10
#define R_FX 11
#define R_STATE 12
#define R_VOL 14
#define R_CUT 15
#define R_RES 16
#define R_TRS 17
#define R_OCT 18
#define R_FMOD 19
#define R_PRE 20
#define GVALX 17                              /* colonna valori globali */

/* campi editabili: 0-7 per voce (col 0..2), 8-14 globali */
#define NFIELD 15
static const char fieldY[NFIELD] =
  {R_AD,R_SR,R_CTRL,R_PW,R_PWS,R_VIB,R_PORT,R_FX,
   R_VOL,R_CUT,R_RES,R_TRS,R_OCT,R_FMOD,R_PRE};

static char presetNo = 0;
static char sel = 0;        /* campo selezionato 0..14 */
static char selCol = 0;     /* voce selezionata 0..2 */
static char voiceNote[3] = {(char)0xFF,(char)0xFF,(char)0xFF};
static unsigned char voiceAge[3] = {0,0,0};
static unsigned char ageTick = 0;
static unsigned char boardPressed[49];
static char hexbuf[8];

static unsigned char calcIdx(unsigned char raw);
static void noteOn(char v, unsigned char raw);
static void noteOff(char v);
static void allNotesOff(void);
static void pollBoard(void);
static void setPreset(char p);
static void pushFilter(void);
static void drawStatic(void);
static void refreshAll(void);
static void refreshIRQ(void);
static unsigned char irqChanged(void);
static void placeCursor(void);
static void highlightSel(void);
static void refreshState(void);
static void pushLive(void);
static void printHex2(char v);
static void printHex3(unsigned v);
static void getHex(char n);
static void editField(void);
static void helpScreen(void);
static void titleScreen(void);
#ifdef SELFTEST
static void selftestSetup(void);
static void selftestTrace(void);
#endif

/*==================== MAIN ====================*/
int main(void)
{
  char a;
  bordercolor(0); bgcolor(0); textcolor(1); cursor(0);
  titleScreen();   /* consuma 1 tasto */
  while (1) {
    clrscr();
    revers(1); cputsxy(0,0," hubbard poly-64 - wersiboard 49 tasti ");
    revers(0);
    textcolor(7);
    cputsxy(0,3,"p = suona+modifica dal vivo (3 voci)");
    cputsxy(0,5,"r = scelta preset strumento hubbard");
    cputsxy(0,7,"h = aiuto (effetti, sid, tasti)");
    cputsxy(0,9,"x = esci al basic");
    textcolor(5);
    cputsxy(0,12,"solo polifonia $df00-$df06, irq 50hz");
    cputsxy(0,13,"secondo la routine di rob hubbard");
    textcolor(1);
    cputsxy(0,20,"strumento attuale:");
    cputsxy(0,21,presetName[(unsigned char)presetNo]);
    do { a = cgetc(); }
    while (a!='p' && a!='r' && a!='h' && a!='x');
    if (a=='x') { clrscr(); return 0; }
    if (a=='r') {
      char msel = presetNo, top = 0;
      clrscr();
      cputsxy(0,2,"su/giu+return, 0-9=salto, stop=menu'");
      while (1) {
        unsigned char i;
        if (msel < top) top = msel;
        if (msel > top+11) top = msel-11;
        for (i=0;i<12;++i) {
          unsigned char idx = (unsigned char)top+i;
          cclearxy(0,4+i,40);
          if (idx >= NPRESET) continue;
          gotoxy(0,4+i);
          cprintf("%c%2d %s", idx==msel?'>':' ', idx, presetName[idx]);
        }
        gotoxy(0,18); cprintf("attuale: %d %s   ",presetNo,presetName[(unsigned char)presetNo]);
        a = cgetc();
        if (a==0x03) break;
        else if (a==0x0d) { setPreset(msel); break; }
        else if (a==0x11) msel = (msel+1)%NPRESET;
        else if (a==0x91) msel = (msel+NPRESET-1)%NPRESET;
        else if (a>='0' && a<='9') { setPreset(a-'0'); break; }
      }
    }
    else if (a=='h') helpScreen();
    else if (a=='p') {
      /*--- modo play+edit ---*/
      setPreset(presetNo);
#ifdef SELFTEST
      selftestSetup();
#endif
      inithubbard();
#ifdef SELFTEST
      noteOn(0,20); noteOn(1,27); noteOn(2,34);
#endif
      drawStatic();
      refreshAll();
      SETHUBBARDIRQ();
      cursor(1);
      while (1) {
        unsigned char quit = 0;
        static unsigned char prevActive[3] = {0,0,0};
        static unsigned char prevNote[3] = {0,0,0};
        unsigned char v, chg = 0;
#ifndef SELFTEST
        pollBoard();              /* note on/off da $DF00 */
#else
        selftestTrace();          /* sparkline cutoff, niente tastiera */
#endif
        for (v=0; v<3; ++v)
          if (v_active[v]!=prevActive[v] || v_note[v]!=prevNote[v]) {
            prevActive[v]=v_active[v]; prevNote[v]=v_note[v]; chg=1;
          }
        if (chg) refreshState();
        if (irqChanged()) { refreshIRQ(); placeCursor(); }
        if (kbhit()) {
          a = cgetc();
          if (a==0x03 || a==' ') quit = 1;          /* run/stop o space */
          else if (a==0x11) { sel=(sel+1)%NFIELD; } /* giu' */
          else if (a==0x91) { sel=(sel+NFIELD-1)%NFIELD; } /* su' */
          else if (a==0x1d && sel<8) selCol=(selCol+1)%3; /* dx: voce */
          else if (a==0x9d && sel<8) selCol=(selCol+2)%3; /* sx: voce */
          else if (a==0x0d) editField();            /* return: modifica */
          else if (a==133) { setPreset((presetNo+NPRESET-1)%NPRESET); pushLive(); refreshAll(); } /* F1 prec */
          else if (a==136) { setPreset((presetNo+1)%NPRESET); pushLive(); refreshAll(); }          /* F7 succ */
          refreshAll();
        }
        if (quit) break;
      }
      cursor(0);
      allNotesOff();
      STOPHUBBARD();
    }
  }
}

/* indice frequenza 0..95 con wrap di ottava stile Hubbard */
static unsigned char calcIdx(unsigned char raw)
{
  unsigned int idx = (unsigned int)raw +
                     (unsigned char)transpose +
                     (unsigned char)octavePoly;
  while (idx >= 96) idx -= 12;
  return (unsigned char)idx;
}

static void noteOn(char v, unsigned char raw)
{
  unsigned char idx = calcIdx(raw);
  unsigned char off = (unsigned char)v * 7;
  v_note[(unsigned char)v] = raw;
  v_active[(unsigned char)v] = 1;
  v_drums[(unsigned char)v] = (i_fx[(unsigned char)v] & 0x01) ? 6 : 0;
  v_freqlo[(unsigned char)v] = freqLo96[idx];
  v_freqhi[(unsigned char)v] = freqHi96[idx];
  voiceNote[(unsigned char)v] = (char)raw;
  voiceAge[(unsigned char)v] = ++ageTick;
  POKE(SI+off,   freqLo96[idx]);
  POKE(SI+off+1, freqHi96[idx]);
  POKE(SI+off+2, v_pulselo[(unsigned char)v]);
  POKE(SI+off+3, v_pulsehi[(unsigned char)v]);
  POKE(SI+off+4, (i_waveform[(unsigned char)v] | 0x01)); /* gate on */
  POKE(SI+off+5, i_ad[(unsigned char)v]);
  POKE(SI+off+6, i_sr[(unsigned char)v]);
  v_waveform[(unsigned char)v] = (i_waveform[(unsigned char)v] | 0x01);
}

static void noteOff(char v)
{
  unsigned char off = (unsigned char)v * 7;
  POKE(SI+off+4, (PEEK(SI+off+4) & 0xFE)); /* gate off -> release */
  v_waveform[(unsigned char)v] &= 0xFE;
  v_active[(unsigned char)v] = 0;
  voiceNote[(unsigned char)v] = (char)0xFF;
}

static void allNotesOff(void)
{
  char v;
  for (v=0; v<3; ++v)
    if (voiceNote[(unsigned char)v] != (char)0xFF) noteOff(v);
}

/* scansione $DF00-$DF06 (0=premuto) + allocator 3 voci con furto */
static void pollBoard(void)
{
  unsigned char b, bit;
  int v, n;
  for (b=0; b<7; ++b) {
    unsigned char val = PEEK(BOARD+b);
    for (bit=0; bit<8; ++bit) {
      int k = b*8+bit;
      if (k >= 49) break;
      boardPressed[k] = (((val>>bit)&1)==0);
    }
  }
  for (v=0; v<3; ++v)
    if (voiceNote[v]!=(char)0xFF && !boardPressed[(unsigned char)voiceNote[v]])
      noteOff((char)v);
  for (n=0; n<49; ++n) if (boardPressed[n]) {
    unsigned char assigned = 0;
    for (v=0; v<3; ++v)
      if (voiceNote[v]==n) { assigned=1; break; }
    if (assigned) continue;
    v = -1;
    { int w; for (w=0;w<3;++w)
        if (voiceNote[w]==(char)0xFF) { v=w; break; } }
    if (v<0) { v=0; { int w; for (w=1;w<3;++w)
      if (voiceAge[w]<voiceAge[v]) v=w; } }
    noteOn((char)v,(unsigned char)n);
  }
}

static void setPreset(char p)
{
  char v;
  presetNo = p;
  for (v=0; v<3; ++v) {
    i_pulselo[(unsigned char)v]  = presetHub[(unsigned char)p][0];
    i_pulsehi[(unsigned char)v]  = presetHub[(unsigned char)p][1];
    i_waveform[(unsigned char)v] = presetHub[(unsigned char)p][2];
    i_ad[(unsigned char)v]       = presetHub[(unsigned char)p][3];
    i_sr[(unsigned char)v]       = presetHub[(unsigned char)p][4];
    i_vibratospeed[(unsigned char)v] = presetHub[(unsigned char)p][5];
    i_pulsespeed[(unsigned char)v]   = presetHub[(unsigned char)p][6];
    i_portamento[(unsigned char)v]   = presetHub[(unsigned char)p][12];
    i_fx[(unsigned char)v]       = presetHub[(unsigned char)p][7];
  }
  filterVolume = presetHub[(unsigned char)p][8];
  resonance    = presetHub[(unsigned char)p][9];
  filterCatOffLow = presetHub[(unsigned char)p][10];
  filterCatOffHi  = presetHub[(unsigned char)p][11];
  filterMod = presetHub[(unsigned char)p][12];
  transpose = presetHub[(unsigned char)p][13];
  /* octavePoly resta globale a 24 */
}

/* scrive subito AD/SR/PW/CTRL/filtro sulle voci attive (cambio preset live) */
static void pushLive(void)
{
  char w;
  pushFilter();
  for (w=0;w<3;++w) if (v_active[(unsigned char)w]) {
    unsigned char off=(unsigned char)w*7;
    v_pulselo[(unsigned char)w]=i_pulselo[(unsigned char)w];
    v_pulsehi[(unsigned char)w]=i_pulsehi[(unsigned char)w];
    v_waveform[(unsigned char)w]=(i_waveform[(unsigned char)w]|0x01);
    POKE(SI+off+2, v_pulselo[(unsigned char)w]);
    POKE(SI+off+3, v_pulsehi[(unsigned char)w]);
    POKE(SI+off+4, v_waveform[(unsigned char)w]);
    POKE(SI+off+5, i_ad[(unsigned char)w]);
    POKE(SI+off+6, i_sr[(unsigned char)w]);
  }
}

static void pushFilter(void)
{
  POKE(SI+0x15, filterCatOffLow);
  POKE(SI+0x16, filterCatOffHi);
  POKE(SI+0x17, resonance);
  POKE(SI+0x18, filterVolume);
}

/*==================== GUI ====================*/
static void drawStatic(void)
{
  unsigned char i;
  clrscr();
  revers(1);
  cputsxy(0,0," hubbard poly-64 - 3 voci $df00 ");
  cputsxy(36,0,"\xa0\xa0\xa0\xa0"); /* heartbeat: colorwash anima */
  revers(0);
  gotoxy(0,1); textcolor(3);
  cprintf("preset %d %s", presetNo, presetName[(unsigned char)presetNo]);
  textcolor(1);
  cputsxy(vx[0],2,"VOCE1");
  cputsxy(vx[1],2,"VOCE2");
  cputsxy(vx[2],2,"VOCE3");
  cputsxy(vx[0],R_AD,"AD");
  cputsxy(vx[1],R_AD,"AD");
  cputsxy(vx[2],R_AD,"AD");
  for (i=0;i<3;++i){
    cputsxy(vx[i],5,"SR");
    cputsxy(vx[i],6,"CTRL");
    cputsxy(vx[i],7,"PW");
    cputsxy(vx[i],8,"PWS");
    cputsxy(vx[i],9,"VIB");
    cputsxy(vx[i],10,"PORT");
    cputsxy(vx[i],11,"FX");
    cputsxy(vx[i],12,"STATO");
  }
  cputsxy(1,14,"VOL $418");
  cputsxy(1,15,"CUTOFF");
  cputsxy(1,16,"RISON");
  cputsxy(1,17,"TRANSP");
  cputsxy(1,18,"OCTAVE");
  cputsxy(1,19,"FLTMOD");
  cputsxy(1,20,"PRESET");
  textcolor(7);
  cputsxy(0,21,"fx:1drm 2sky 4arp flt:08 10sw+ 20sw-");
  cputsxy(0,22,"wave:10T 20S 40Q 80N +02syn +04ring");
  textcolor(5);
  cputsxy(0,23,"suona! curs+return=edit f1/f7=preset");
  cputsxy(0,24,"space=menu' irq:");
  textcolor(1);
  for (i=0;i<3;++i) { (void)i; }
}

static void printHex2(char v)
{
  itoa(v, hexbuf, 16);
  if (strlen(hexbuf)==1) { cputc('0'); cputs(strlower(hexbuf)); }
  else cputs(strlower(hexbuf));
}

static void printHex3(unsigned v)
{
  ltoa(v, hexbuf, 16);
  if (strlen(hexbuf)==1) cputs("00");
  else if (strlen(hexbuf)==2) cputc('0');
  cputs(strlower(hexbuf));
}

static void refreshAll(void)
{
  unsigned char v;
  cclearxy(0,1,39); gotoxy(0,1); textcolor(3);
  cprintf("preset %d %s", presetNo, presetName[(unsigned char)presetNo]);
  textcolor(1);
  for (v=0; v<3; ++v) {
    char w = i_waveform[v], fx = i_fx[v];
    gotoxy(vx[v]+5, R_AD);  printHex2(i_ad[v]);
    gotoxy(vx[v]+5, R_SR);  printHex2(i_sr[v]);
    gotoxy(vx[v]+5, R_CTRL); printHex2(w);
    cputc((w&0x10)?'T':'.'); cputc((w&0x20)?'S':'.');
    cputc((w&0x40)?'Q':'.'); cputc((w&0x80)?'N':'.');
    cputc((w&0x02)?'Y':'.'); cputc((w&0x04)?'R':'.');
    gotoxy(vx[v]+5, R_PW);
    printHex2(i_pulsehi[v]); printHex2(i_pulselo[v]);
    gotoxy(vx[v]+5, R_PWS); printHex2(i_pulsespeed[v]);
    gotoxy(vx[v]+5, R_VIB); printHex2(i_vibratospeed[v]);
    gotoxy(vx[v]+5, R_PORT); printHex2(i_portamento[v]);
    gotoxy(vx[v]+5, R_FX);  printHex2(fx);
    cputc(' ');
    cputc((fx&0x01)?'D':'.'); cputc((fx&0x02)?'S':'.');
    cputc((fx&0x04)?'A':'.'); cputc((fx&0x08)?'F':'.'); cputc((fx&0x30)?'W':'.');
    gotoxy(vx[v]+5, R_STATE);
    if (v_active[v]) cprintf("on %02d", v_note[v]);
    else cputs("off  ");
  }
  gotoxy(GVALX, R_VOL); printHex2(filterVolume);
  cputs((filterVolume&0x10)?" LP": " --");
  cputs((filterVolume&0x20)?" BP": " --");
  cputs((filterVolume&0x40)?" HP": " --");
  gotoxy(GVALX, R_CUT);
  printHex3(((unsigned)(unsigned char)filterCatOffHi<<3) |
            ((unsigned char)filterCatOffLow & 7));
  gotoxy(GVALX, R_RES); printHex2(resonance);
  cputs(" 123:");
  cputc((resonance&0x01)?'1':'.');
  cputc((resonance&0x02)?'2':'.');
  cputc((resonance&0x04)?'3':'.');
  gotoxy(GVALX, R_TRS);  printHex2(transpose);
  gotoxy(GVALX, R_OCT);  printHex2(octavePoly);
  gotoxy(GVALX, R_FMOD); printHex2(filterMod);
  gotoxy(GVALX, R_PRE);  cprintf("%d %s ", presetNo,
                                presetName[(unsigned char)presetNo]);
  refreshIRQ();
  highlightSel();
  placeCursor();
}

/* ridisegna solo la riga STATO (chiamata quando cambia l'attivita' voci) */
static void refreshState(void)
{
  unsigned char v;
  textcolor(1); revers(0);
  for (v=0; v<3; ++v) {
    gotoxy(vx[v]+5, R_STATE);
    if (v_active[v]) cprintf("on %02d", v_note[v]);
    else cputs("off  ");
  }
  placeCursor();
}

/* evidenzia il campo selezionato in reverse: sai sempre dove sei */
static void highlightSel(void)
{
  unsigned char v = (unsigned char)selCol;
  if (sel < 8) gotoxy(vx[v]+5, fieldY[(unsigned char)sel]);
  else gotoxy(GVALX, fieldY[(unsigned char)sel]);
  revers(1);
  switch (sel) {
    case 0: printHex2(i_ad[v]); break;
    case 1: printHex2(i_sr[v]); break;
    case 2: printHex2(i_waveform[v]); break;
    case 3: printHex2(i_pulsehi[v]); printHex2(i_pulselo[v]); break;
    case 4: printHex2(i_pulsespeed[v]); break;
    case 5: printHex2(i_vibratospeed[v]); break;
    case 6: printHex2(i_portamento[v]); break;
    case 7: printHex2(i_fx[v]); break;
    case 8: printHex2(filterVolume); break;
    case 9: printHex3(((unsigned)(unsigned char)filterCatOffHi<<3) |
                       ((unsigned char)filterCatOffLow & 7)); break;
    case 10: printHex2(resonance); break;
    case 11: printHex2(transpose); break;
    case 12: printHex2(octavePoly); break;
    case 13: printHex2(filterMod); break;
    case 14: cputc('0'+presetNo); break;
  }
  revers(0);
}

/* mostra i 4 byte color-ram animati dall'IRQ (prova di vita) */
static void refreshIRQ(void)
{
  unsigned char i;
  gotoxy(17,24);
  for (i=0;i<4;++i)
    cputc("0123456789abcdef"[PEEK(0xD800+36+i)&0x0f]);
}

static unsigned char irqChanged(void)
{
  static unsigned char cache[4] = {0xff,0xff,0xff,0xff};
  unsigned char i, diff = 0;
  for (i=0;i<4;++i) {
    unsigned char v = PEEK(0xD800+36+i)&0x0f;
    if (v != cache[i]) { cache[i]=v; diff=1; }
  }
  return diff;
}

static void placeCursor(void)
{
  if (sel < 8) gotoxy(vx[(unsigned char)selCol]+5, fieldY[(unsigned char)sel]);
  else gotoxy(GVALX, fieldY[(unsigned char)sel]);
}

static int hexVal(char c)
{
  if (c>='0'&&c<='9') return c-'0';
  if (c>='a'&&c<='f') return c-'a'+10;
  if (c>='A'&&c<='F') return c-'A'+10;
  return -1;
}

/* legge n cifre esadecimali (accetta maiuscole/minuscole) */
static void getHex(char n)
{
  char i, a;
  for (i=0;i<n;++i){
    int h;
    do { a=cgetc(); h=hexVal(a); } while (h<0);
    cputc(a); hexbuf[i]=a;
  }
  hexbuf[n]=0;
}

static void editField(void)
{
  char v = selCol;
  cursor(1);
  if (sel < 8) gotoxy(vx[(unsigned char)v]+5, fieldY[(unsigned char)sel]);
  else gotoxy(GVALX, fieldY[(unsigned char)sel]);
  switch (sel) {
    case 0: getHex(2); i_ad[(unsigned char)v]=strtol(hexbuf,NULL,16); break;
    case 1: getHex(2); i_sr[(unsigned char)v]=strtol(hexbuf,NULL,16); break;
    case 2: getHex(2); i_waveform[(unsigned char)v]=strtol(hexbuf,NULL,16); break;
    case 3: { unsigned u; getHex(3); u=strtol(hexbuf,NULL,16);
              i_pulsehi[(unsigned char)v]=(u>>8)&0x0f;
              i_pulselo[(unsigned char)v]=u&0xff; } break;
    case 4: getHex(2); i_pulsespeed[(unsigned char)v]=strtol(hexbuf,NULL,16); break;
    case 5: getHex(2); i_vibratospeed[(unsigned char)v]=strtol(hexbuf,NULL,16); break;
    case 6: getHex(2); i_portamento[(unsigned char)v]=strtol(hexbuf,NULL,16); break;
    case 7: getHex(2); i_fx[(unsigned char)v]=strtol(hexbuf,NULL,16); break;
    case 8: getHex(2); filterVolume=strtol(hexbuf,NULL,16); break;
    case 9: { unsigned u; char w; getHex(3); u=strtol(hexbuf,NULL,16);
              filterCatOffLow=u&0x07; filterCatOffHi=(u>>3)&0xff;
              for (w=0;w<3;++w) filterSweep[(unsigned char)w]=filterCatOffHi; } break;
    case 10: getHex(2); resonance=strtol(hexbuf,NULL,16); break;
    case 11: getHex(2); transpose=strtol(hexbuf,NULL,16); break;
    case 12: getHex(2); octavePoly=strtol(hexbuf,NULL,16); break;
    case 13: getHex(2); filterMod=strtol(hexbuf,NULL,16); break;
    case 14: setPreset((presetNo+1)%NPRESET); break;  /* succ., o F1/F7 */
  }
  pushFilter();
  { char w; for (w=0;w<3;++w) if (v_active[(unsigned char)w]) {
      unsigned char off=(unsigned char)w*7;
      POKE(SI+off+5, i_ad[(unsigned char)w]);
      POKE(SI+off+6, i_sr[(unsigned char)w]);
  } }
  refreshAll();
}

static void helpScreen(void)
{
  clrscr();
  revers(1); cputsxy(0,0," hubbard poly-64 - aiuto ");
  revers(0);
  cputsxy(0,2,"tastiera $df00-$df06: 49 tasti, 3 voci");
  cputsxy(0,3,"furto voce piu' vecchia se premi 4+ tasti");
  cputsxy(0,5,"FX (istrum. 8 byte di hubbard):");
  cputsxy(0,6,"bit0=drums noise+slide  bit1=skydive");
  cputsxy(0,7,"bit2=arpeggio ottava   bit3=filtermod");
  cputsxy(0,8,"08/10/20=filtro:08tri 10saw+ 20/30saw-");
  cputsxy(0,9,"CTRL: 10 tri 20 saw 40 quad 80 noise");
  cputsxy(0,10,"02 sync 04 ring 01 gate (auto on/off)");
  cputsxy(0,12,"VIB=profondita' vibrato  PWS=vel. pulse");
  cputsxy(0,13,"PORT: bit0 dir(0 su/1 giu'), resto vel.");
  cputsxy(0,14,"TRANSP=OCT=spostano nota (wrap -12)");
  cputsxy(0,11,"cutoff condiviso: media voci+slew anti-click");
  cputsxy(0,15,"VOL $418: bit4 LP 5 BP 6 HP + volume");
  cputsxy(0,16,"RES $417: hi=nanza, bit0-2 filtro voci");
  cputsxy(0,17,"sync/ring polifonici: cluster metallici");
  cputsxy(0,18,"cursore=muovi  dx/sx=voce  return=edit");
  cputsxy(0,19,"valori esadecimali, space=menu'");
  cputsxy(0,21,"premi un tasto");
  cgetc();
}

static void titleScreen(void)
{
  unsigned char i;
  clrscr();
  for (i=0;i<40;++i){ cputcxy(i,5,160); cputcxy(i,10,160); }
  revers(1);
  cputsxy(8,6,"HUBBARD POLY-64");
  cputsxy(4,7,"wersiboard 49 tasti - 3 voci");
  cputsxy(6,8,"routine di rob hubbard");
  revers(0);
  cputsxy(8,12,"premi un tasto");
  cgetc();
}

#ifdef SELFTEST
/* Autotest senza tastiera: note fisse + filtro instradato; disegna su
 * riga 23 lo sparkline del cutoff (0-7) per verificare le forme d'onda
 * dello sweep. Si compila con -DSELFTEST (il build normale e' identico). */
#ifndef SELFTEST_FX
#define SELFTEST_FX 8
#endif
#ifndef SELFTEST_MOD
#define SELFTEST_MOD 4
#endif
static unsigned char cutTrace[80];
static unsigned char cutIdx = 0, cutTick = 0, cutLast = 0, cutCount = 0;
static unsigned char stMn = 0xFF, stMx = 0, stWr = 0, stFl = 0, stPrev = 0x40;
static signed char stSign = 0;

static void selftestSetup(void)
{
  char v;
  for (v=0; v<3; ++v) {
    i_fx[(unsigned char)v] = SELFTEST_FX;
    i_ad[(unsigned char)v] = 0x00;
    i_sr[(unsigned char)v] = 0xF4;
    i_waveform[(unsigned char)v] = 0x41;
  }
  filterVolume = 0x1F; resonance = 0xF1;
  filterCatOffLow = 0; filterCatOffHi = 0x40; filterMod = SELFTEST_MOD;
  transpose = 12; octavePoly = 24;
}

static void selftestTrace(void)
{
  unsigned char cur = filterSweep[0];   /* ground truth, niente PEEK */
  unsigned char i;
  if (cur != stPrev) {            /* statistica: min/max/wrap/flip */
    unsigned char d = cur>stPrev ? cur-stPrev : stPrev-cur;
    if (d > 0x40) { if (stWr < 99) ++stWr; }   /* salto brusco = wrap */
    else {
      signed char s = cur>stPrev ? 1 : -1;     /* inversione = flip */
      if (stSign != 0 && s != stSign && stFl < 99) ++stFl;
      stSign = s;
    }
    stPrev = cur;
    if (cur < stMn) stMn = cur;
    if (cur > stMx) stMx = cur;
  }
  if (cur != cutLast) {
    cutLast = cur;
    if (++cutTick >= 8) {
      cutTick = 0;
      cutTrace[cutIdx] = cur;
      cutIdx = (cutIdx+1)%80;
      if (cutCount < 80) ++cutCount;
    }
  }
  for (i=0; i<80; ++i) {                /* sparkline su righe 21-22 */
    unsigned char v, lvl;
    gotoxy(i%40, i<40?21:22);
    if (i < 80-cutCount) { cputc(' '); continue; }
    v = cutTrace[(cutIdx+i)%80];
    lvl = 0;
    if (v >= 8) { lvl = (unsigned char)(((unsigned)v-8)*8/0xE8); if (lvl > 7) lvl = 7; }
    cputc('0'+lvl);
  }
  gotoxy(0,23); cclearxy(0,23,40); gotoxy(0,23);
  cprintf("MN%02X MX%02X WR%02X FL%02X", stMn, stMx, stWr, stFl);
  placeCursor();
}
#endif
