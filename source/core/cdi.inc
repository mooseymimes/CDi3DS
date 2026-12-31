// cdi.inc: the CD-i, put together. A picture has 262 lines; after each line the video chip reads its lists, the other chips count, and the processor runs a line's worth of its program.
#include "cdi.h"
#include <string.h>
#include <stdlib.h>
#ifdef PC
#include <stdio.h>
#endif
#ifdef SLOW68
#error the slow processor is not part of this
#else
#include "m68fast.inc"
#endif
static struct { u8 lir, lirPend, picr1, picr2, pend; u8 uart[16]; u16 rr, t[3]; u8 tsr, tcr; u8 i2c[16]; u16 mtc[2]; u32 mac[2], dac[2]; u8 csr[2], ocr[2], dcr[2], scr[2], ccr[2]; u16 mmu[64]; u32 clocks; } chip; // the devices on the processor's own chip; pend: 1 timer, 2 serial out
static void irqTell(void);
static u8* lasting; bool cdiLastingNew; u32 cdiPlace; 
static void busErr(u32 a) { fault = 1; faultAt = a; }
#include "disc.inc"
#include "helper.inc"
#include "video.inc"
static void irqTell(void) { int l = 0, v = 0, k;
	if ((dsc.abuf|dsc.xbuf)&0x8000) { l = 4; v = dsc.vec ? dsc.vec : 15; }
	if (chip.lirPend&0x80 && (k = chip.lir>>4&7) > l) { l = k; v = 56+k; }
	if ((chip.pend&1) && (k = chip.picr1&7) > l) { l = k; v = 56+k; }
	if ((chip.pend&2) && (k = chip.picr2&7) > l) { l = k; v = 56+k; }
	for (int c = 0; c < 2; c++) if (chip.csr[c]&0x80 && chip.ccr[c]&8 && (k = chip.ccr[c]&7) > l) { l = k; v = 56+k; }
	if (l < 2 && (hlp.irq[0]||hlp.irq[1]||hlp.irq[2]||hlp.irq[3])) { l = 2; v = 26; }
	irqLevel = l; irqVector = v; }
static void irqTaken(void) { const int l = irqLevel, v = irqVector; if (v == 56+l) { if (chip.lirPend&0x80 && (chip.lir>>4&7) == l) chip.lirPend &= ~0x80; else if (chip.pend&1 && (chip.picr1&7) == l) chip.pend &= ~1; else chip.pend &= ~2; } m.stopped = 0; trap68(v); m.imask = l; irqTell(); }
static void uartSay(u32 v) { static char b[120]; static int n; if (v >= 32 && v < 127) b[n++] = v; if ((v == 13 || v == 10 || n == 118) && n) { b[n] = 0; n = 0; cdiSay("serial: %s", b); } }
static u32 onChip(u32 a, bool wr, u32 v) { // one byte
	const u32 r = a&0xFFFF; if (r == 0x1001) { if (wr) { chip.lir = v&0x77; if (v&0x80 && !(v&8)) chip.lirPend &= ~0x80; else if (v&0x80) chip.lirPend = 0; irqTell(); } return chip.lir; }
	if (r >= 0x2001 && r <= 0x2009) { if (wr) chip.i2c[r&15] = v; return r == 0x2005 ? 0x10 : chip.i2c[r&15]; }
	if (r >= 0x2011 && r <= 0x201B) { if (wr) { chip.uart[r&15] = v; if (r == 0x2019) uartSay(v); if (r == 0x2017 || r == 0x2019) { if ((chip.uart[7]&12) == 4) chip.pend |= 2; else chip.pend &= ~2; irqTell(); } return 0; } return r == 0x2013 ? 0x0C : r == 0x201B ? 0 : r == 0x2017 ? chip.uart[7]|0x80 : r == 0x2015 ? chip.uart[5]|8 : chip.uart[r&15]; }
	if (r == 0x2020) { if (wr) chip.tsr &= ~v; return chip.tsr; } if (r == 0x2021) { if (wr) chip.tcr = v; return chip.tcr; }
	if (r >= 0x2022 && r < 0x202A) { u16* t = r < 0x2024 ? &chip.rr : chip.t+((r-0x2024)>>1); if (wr) *t = r&1 ? (*t&0xFF00)|v : (*t&0xFF)|v<<8; return r&1 ? *t&255 : *t>>8; }
	if (r == 0x2045) { if (wr) { chip.picr1 = v&0x77; if (v&8) chip.pend &= ~1; irqTell(); } return chip.picr1; } if (r == 0x2047) { if (wr) { chip.picr2 = v&0x77; if (v&8) chip.pend &= ~2; irqTell(); } return chip.picr2; }
	if (r >= 0x4000 && r < 0x4080) { const int c = r>>6&1; u8* p = NULL; switch (r&63) { case 0: if (wr) { chip.csr[c] &= ~(v&0xB0); irqTell(); } return chip.csr[c]; case 1: return 0; case 4: p = chip.dcr+c; break; case 5: p = chip.ocr+c; break; case 6: p = chip.scr+c; break; case 7: if (wr) { chip.ccr[c] = v&0x7F; if (v&0x80) chip.csr[c] |= 0x80; irqTell(); } return chip.ccr[c];
		case 10: if (wr) chip.mtc[c] = (chip.mtc[c]&0xFF)|v<<8; return chip.mtc[c]>>8; case 11: if (wr) chip.mtc[c] = (chip.mtc[c]&0xFF00)|v; return chip.mtc[c]&255; default: if ((r&63) >= 12 && (r&63) < 24 && (r&15) >= (r&16 ? 4 : 12)) { u32* q = r&16 ? chip.dac+c : chip.mac+c; const int s = 24-(r&3)*8; if (wr) *q = (*q&~(255u<<s))|v<<s; return *q>>s&255; } } if (p) { if (wr) *p = v; return *p; } return 0; }
	if (r >= 0x8000 && r < 0x8080) { u16* t = chip.mmu+((r&127)>>1); if (wr) *t = r&1 ? (*t&0xFF00)|v : (*t&0xFF)|v<<8; return r&1 ? *t&255 : *t>>8; } return 0; }
static u32 ioR8(u32 a) { if (a>>16 == 0x8000) return onChip(a, false, 0); if (a>>16 == 0x30) { if ((a&0xFFFF) < 0x3C00) return discMem[a&0x3FFF]; const u32 v = discRead(a&0x3FE); return a&1 ? v&255 : v>>8; } if (a>>16 == 0x31) return (a&0x8000) ? 0xFF : a&1 && (a&0x7FFF) < 8 ? helperRead(a>>1&3) : 0; if (a>>14 == 0xC8) return a&1 ? 0xFF : lasting[(a&0x3FFF)>>1]; if (a >= 0x4FFFE0 && a < 0x500000) { const u32 v = vidRead(a&30); return a&1 ? v&255 : v>>8; } busErr(a); return 0xFF; }
static u32 ioR16(u32 a) { if (a>>16 == 0x30) return (a&0xFFFF) < 0x3C00 ? g16(discMem+(a&0x3FFE)) : (a&0xFFFF) < 0x4000 ? discRead(a&0x3FE) : 0; if (a >= 0x4FFFE0 && a < 0x500000) return vidRead(a&30); const u32 h = ioR8(a); return fault ? 0xFFFF : h<<8|ioR8(a+1); }
static void ioW16(u32 a, u32 v) { if (a>>16 == 0x30) { if ((a&0xFFFF) < 0x3C00) s16_(discMem+(a&0x3FFE), v); else if ((a&0xFFFF) < 0x4000) discWrite(a&0x3FE, v&0xFFFF); return; } if (a >= 0x4FFFE0 && a < 0x500000) { vidWrite(a&30, v&0xFFFF); return; } ioW8(a, v>>8&255); if (!fault) ioW8(a+1, v&255); }
static void ioW8(u32 a, u32 v) { if (a>>16 == 0x8000) { onChip(a, true, v); return; } if (a>>16 == 0x30) { if ((a&0xFFFF) < 0x3C00) discMem[a&0x3FFF] = v; else if ((a&0xFFFF) < 0x4000) { const u32 o = discRead(a&0x3FE); discWrite(a&0x3FE, a&1 ? (o&0xFF00)|v : (o&255)|v<<8); } return; } if (a>>16 == 0x31) { if (a&1 && (a&0x7FFF) < 8 && !(a&0x8000)) helperWrite(a>>1&3, v); return; } if (a>>14 == 0xC8) { if (!(a&1) && lasting[(a&0x3FFF)>>1] != v) { lasting[(a&0x3FFF)>>1] = v; cdiLastingNew = true; } return; }
	if (a >= 0x4FFFE0 && a < 0x500000) { const int c = (a&31) < 16; const u32 o = (a&15) < 2 ? vid.csr[c] : vidRead(a&30); vidWrite(a&30, a&1 ? (o&0xFF00)|v : (o&255)|v<<8); return; } if (a-0x400000 < 0x80000) return; busErr(a); }
#ifndef CLOCKS
#define CLOCKS 575 // of a 68000, in a line: 961 of the 68070, whose instructions take longer
#endif
#ifdef SLOW68
static u32 runs68; static void (*spy)(u32 pc);
static void run68(void) { while (m.cyc < 0) { if (irqLevel > m.imask) irqTaken(); if (m.stopped) { m.cyc = 0; return; } const u32 at = m.pc; if (spy) spy(at); step68(); runs68++; if (fault) { fault = 0; busFrame(faultAt, 2); } if (m.pc&1) busFrame(m.pc, 3); } }
static void sub68(u32 till) { for (int i = 0; i < 20000 && m.pc != till && !fault; i++) step68(); }
#endif
bool cdiStart(const u8* rom, u8* a, u8* b, u8* last) {
#ifndef SLOW68
#ifdef PC
	static u16 table[65536]; kind68 = table;
#endif
	if (!codeMake()) return false;
#endif
	 memset(&m, 0, sizeof m); memset(&chip, 0, sizeof chip); memset(&dsc, 0, sizeof dsc); discHeld = mapWaits = mapRest = 0; memset(&hlp, 0, sizeof hlp); memset(&vid, 0, sizeof vid); memset(discMem, 0, sizeof discMem); memset(a, 0, 0x80000); memset(b, 0, 0x80000); memset(area, 0, sizeof area); area[0] = a; area[4] = b; area[8] = (u8*)rom; lasting = last; memcpy(a, rom, 8);
	dsc.chan = ~0u; dsc.achan = 0xFFFF; dsc.vec = 15; for (int i = 0; i < 4; i++) dsc.level[i] = 255; m.a[7] = g32(rom); m.pc = g32(rom+4); m.s = 1; m.imask = 7; return m.pc-0x400000 < 0x80000; }
void cdiPointer(int dx, int dy, int b) { int x = hlp.x+dx, y = hlp.y+dy; x = x < 0 ? 0 : x > 767 ? 767 : x; y = y < 0 ? 0 : y > 559 ? 559 : y; if (x == hlp.x && y == hlp.y && b == hlp.b) return; hlp.x = x; hlp.y = y; hlp.b = b; helperPointer(); }
void cdiGoOn(bool no) { hlp.noDisc = no; }
static void facesLook(void); static void facesRuns(void); void cdiPicture(void) { static u32 ticks; helperTick(); facesLook(); for (int l = 0; l < CDI_LINES; l++) { chip.clocks += 961; const u32 k = chip.clocks/96; chip.clocks %= 96; if (chip.t[0]+k > 0xFFFF) { chip.t[0] = chip.rr+(chip.t[0]+k-0x10000); chip.tsr |= 0x80; chip.pend |= 1; irqTell(); } else chip.t[0] += k;
	ticks += 75*discPace(); if (ticks >= 60*CDI_LINES) { ticks -= 60*CDI_LINES; discTick(); } vidLine(l); m.cyc -= CLOCKS; run68(); facesRuns(); } cdiPlace = m.pc; }
#include "hand.inc"
#include "show.inc"
#include "planes.inc"
#include "depth.inc"
#if defined(PC) && !defined(SLOW68)
void pcDisc(u32* d) { d[0] = dsc.sectors; d[1] = dsc.sounds; d[2] = dsc.mode; d[3] = dsc.lba; }
#ifdef COUNT68
void pcWork(int pic) { static u32 was[M68_KINDS], w2[4]; static u32 kinds[M68_KINDS]; u64 n = 0; for (int i = 0; i < M68_KINDS; i++) { kinds[i] = count68[i]-was[i]; was[i] = count68[i]; n += kinds[i]; } printf("WORK %d: %u thousand instructions, %u runs, %u sectors, %u sounds%s, planes %d/%d lines %d/%d, slow lines %u; most:", pic, (u32)(n/1000), runs68-w2[0], dsc.sectors-w2[1], dsc.sounds-w2[2], dsc.map ? " (memory)" : "", modeOf(0), modeOf(1), vid.ddr[0]>>8&3, vid.ddr[1]>>8&3, plSlow-w2[3]); w2[0] = runs68; w2[1] = dsc.sectors; w2[2] = dsc.sounds; w2[3] = plSlow; printf(" lines A drawn %u same %u, B drawn %u same %u, table %x %x;", lineN[0][0], lineN[0][1], lineN[1][0], lineN[1][1], plGrp[0][0], plGrp[1][0]); memset(lineN, 0, sizeof lineN); for (int k = 0; k < 7; k++) { int b = 0; for (int i = 0; i < M68_KINDS; i++) if (kinds[i] > kinds[b]) b = i; printf(" %d:%.0f%%", b, 100.*kinds[b]/(double)n); kinds[b] = 0; } puts(""); }
#endif
void pcEnd(void) { cdiSay("runs %u, pc %x sr %x stopped %d irq %d; disc cmd %x mode %d sectors %u sounds %u; ill %x", runs68, m.pc, getSR(), m.stopped, irqLevel, dsc.cmd, dsc.mode, dsc.sectors, dsc.sounds, ill68);
#ifdef COUNT68
	for (int i = 0; i < M68_KINDS; i++) if (count68[i]) fprintf(stderr, "%d %u\n", i, count68[i]);
#endif
}
#endif
#if defined(PC) && defined(SLOW68)
static void trace_(u32 pc) { fprintf(stderr, "%06x %04x  d %x %x %x %x %x a %x %x %x %x sp %x\n", pc, rd16(pc), m.d[0], m.d[1], m.d[2], m.d[3], m.d[7], m.a[0], m.a[1], m.a[2], m.a[6], m.a[7]); }
void pcTrace(int on) { spy = on ? trace_ : NULL; }
void pcEnd(void) { cdiSay("steps %u, pc %x sr %x stopped %d irq %d; video dcr %x %x csr %x %x icm %x tcr %x por %x pics %u; disc cmd %x mode %d sectors %u sounds %u; ill %x", runs68, m.pc, getSR(), m.stopped, irqLevel, vid.dcr[0], vid.dcr[1], vid.csr[0], vid.csr[1], vid.icm, vid.tcr, vid.por, vid.pics, dsc.cmd, dsc.mode, dsc.sectors, dsc.sounds, ill68); }
#endif
// everything the machine is at this moment, piece by piece: to keep it or to put it back
void cdiKeep(void (*one)(void*, size_t)) { one(&m, sizeof m); one(&chip, sizeof chip); one(&dsc, sizeof dsc); one(&hlp, sizeof hlp); one(&vid, sizeof vid); one(discMem, sizeof discMem); one(area[0], 0x80000); one(area[4], 0x80000); one(lasting, 0x2000); irqTell(); }
#if defined(PC) && defined(SLOW68)
// for measuring: how often the program comes to a place (offsets in cdi_link; the module is looked for in memory)
u32 cdiFind(void) { static const u8 name[] = "cdi_link"; for (int p = 0; p < 2; p++) for (u32 a = 0; a < 0x7FF00; a += 2) { const u8* q = area[p*4]+a; if (q[0] == 0x4A && q[1] == 0xFC && g32(q+4) == 133780 && !memcmp(q+g32(q+12), name, 8)) return p*0x200000+a; } return 0; }
static u32 cnt_[4], at_[4]; static void count_(u32 pc) { for (int i = 0; i < 4; i++) cnt_[i] += pc == at_[i]; }
void pcCount(const u32* off) { const u32 b = cdiFind(); cdiSay("cdi_link at %x", b); for (int i = 0; i < 4; i++) { at_[i] = b+off[i]; cnt_[i] = 0; } spy = count_; }
void pcCounted(void) { cdiSay("counted %u %u %u %u, a5 %x", cnt_[0], cnt_[1], cnt_[2], cnt_[3], m.a[5]); spy = NULL; }
#endif
#ifdef PC
void pcTough(void) { if (facesPlaying() && hand.a5) wr32(hand.a5-VAR(0x279C), 0); }
void pcGive(void) { const char* one = getenv("GIVE"); if (one && *one) { for (int i = 0; i < 13; i++) wr16(hand.a5-VAR(0x2B9A)+i*2, i == atoi(one)); return; } for (int i = 0; i < 13; i++) if (hand.a5) wr16(hand.a5-VAR(0x2B9A)+i*2, i == 2 || i == 12 ? 0 : 10+i); cdiSay("a5 %x, now %x, base %x, rope %d, in hand %d, playAge %d", hand.a5, m.a[5], hand.base, facesCount(8), facesThing(-1), hand.playAge); }
void pcPlace(void) { cdiSay("Link %d %d tile %d %d thing %d", (s32)V32(0x1E06), (s32)V32(0x1E02), (s32)V32(0x1DFE), (s32)V32(0x1DFA), rd8(hand.a5-VAR(0x27D0))); }
#endif
#if defined(PC) && defined(SLOW68)
static u32 prof[0x480000>>1]; static u32 profN; static void prof_(u32 pc) { profN++; if (pc < 0x480000) prof[pc>>1]++; } void pcProf(int on) { if (on) { memset(prof, 0, sizeof prof); profN = 0; spy = prof_; return; } spy = NULL; const u32 g = cdiFind(); cdiSay("profile of %u", profN); for (int k = 0; k < 45; k++) { u32 b = 0; for (u32 i = 0; i < 0x240000; i++) if (prof[i] > prof[b]) b = i; const u32 pc = b*2; if (!prof[b]) break; printf("%6x %5.2f%% %s%x op %04x %04x %04x\n", pc, 100.*prof[b]/profN, pc-g < 0x20000 ? "game+" : pc >= 0x400000 ? "rom " : "", pc-g < 0x20000 ? pc-g : pc, rd16(pc), rd16(pc+2), rd16(pc+4)); prof[b] = 0; } }
#endif
#ifdef PC
void pcPages(u32* a, u32* b) { plTo[0] = a; plTo[1] = b; }
u32* pcPage(int c) { return plTo[c]; }
void pcFlip(void) { static u32 other[2][512*256]; static u32* first[2]; if (!first[0]) { first[0] = plTo[0]; first[1] = plTo[1]; } plPage ^= 1; plTo[0] = plPage ? other[0] : first[0]; plTo[1] = plPage ? other[1] : first[1]; } // two pages that take turns, as on the console
void pcDeep(float* b, float* f, int* k, int* c, int* l) { *b = dpFlat+dpTilt; *f = dpFigures; *k = dpKind; *c = dpCut; *l = dpLit; }
int pcMix(char* s) { int n = 0; for (int i = 0; i < 1440; i++) n += !!plOcc[i/48][i%48]; sprintf(s, "scene %d%s, parts %d, front %c, %s, A kind %d light %d, B kind %d light %d, see-through %x", facesScene(), hand.base ? "" : " (no game)", plParts, vid.por ? 'B' : 'A', vid.tcr&0x800000 ? "not mixed" : "MIXED", modeOf(0), (int)(vid.wf[0]&63)>>3, modeOf(1), (int)(vid.wf[1]&63)>>3, vid.tcr&0xFFF); return n; }
int pcSlabs(float* o) { depthMake(hand.base ? facesScene() : DP_START); for (int i = 0; i < slabs; i++, o += 7) { const Slab* s = slab+i; const float q[7] = { s->x0, s->y0, s->x1, s->y1, s->top, s->low, s->plane }; memcpy(o, q, sizeof q); } return slabs; }
#endif
