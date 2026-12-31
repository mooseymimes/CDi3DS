// The processor of the CD-i once more, fast: m68k.inc (written by mk68.cjs) has one routine for every instruction, and each jumps straight to the next one. Here the program lies in the memory of the machine, with its own order of bytes.
// Whatever happens (interrupts, time) is looked at when the program jumps; a straight piece is never long. m68.inc is the slow one, to compare with.
typedef struct { union { u32 r[16]; struct { u32 d[8], a[8]; }; }; u32 pc, other, v, c, x, z; s32 n; int s, imask, stopped; s32 cyc, again; } M68; // n, z: sign and "is not 0" of the last result; v: its top bit; other: the stack that is not in use; again: time that is left when an interrupt cuts in
static M68 m; static bool facesCall(int k); static int irqLevel, irqVector; static u32 fault, faultAt, ill68; static u8* area[16];
static u32 ioR16(u32 a), ioR8(u32 a); static void ioW16(u32 a, u32 v), ioW8(u32 a, u32 v);
static inline u32 g16(const u8* p) { return __builtin_bswap16(*(const u16*)(const void*)p); } static inline u32 g32(const u8* p) { u32 v; memcpy(&v, p, 4); return __builtin_bswap32(v); }
static inline void s16_(u8* p, u32 v) { *(u16*)(void*)p = __builtin_bswap16((u16)v); } static inline void s32_(u8* p, u32 v) { v = __builtin_bswap32(v); memcpy(p, &v, 4); }
static u32 rd16(u32 a) { const u8* p = a < 0x800000 ? area[a>>19] : NULL; return p ? g16(p+(a&0x7FFFE)) : ioR16(a); } static u32 rd8(u32 a) { const u8* p = a < 0x800000 ? area[a>>19] : NULL; return p ? p[a&0x7FFFF] : ioR8(a); } static u32 rd32(u32 a) { const u32 h = rd16(a); return h<<16|rd16(a+2); }
static void wr16(u32 a, u32 v) { if (a < 0x400000 && area[a>>19]) s16_(area[a>>19]+(a&0x7FFFE), v); else ioW16(a, v); } static void wr32(u32 a, u32 v) { wr16(a, v>>16); wr16(a+2, v&0xFFFF); } static void wr8(u32 a, u32 v) { if (a < 0x400000 && area[a>>19]) area[a>>19][a&0x7FFFF] = v; else ioW8(a, v&255); }
static u32 f16(void) { const u32 v = rd16(m.pc); m.pc += 2; return v; } static void flagsTst8(u32 v) { m.n = (s32)(v<<24); m.z = v; m.v = m.c = 0; }
static u32 getSR(void) { return (u32)m.s<<13|m.imask<<8|m.x<<4|(u32)(m.n < 0)<<3|(u32)!m.z<<2|m.v>>31<<1|m.c; } static void flagsTo(u32 t) { m.x = t>>4&1; m.n = t&8 ? -1 : 0; m.z = !(t>>2&1); m.v = t&2 ? ~0u : 0; m.c = t&1; }
static void setSR(u32 v) { const int s = v>>13&1; if (s != m.s) { const u32 t = m.a[7]; m.a[7] = m.other; m.other = t; m.s = s; } m.imask = v>>8&7; flagsTo(v); }
static void trap68(int vec) { const u32 sr = getSR(); setSR(sr|0x2000); m.a[7] -= 8; wr16(m.a[7]+6, vec*4); wr32(m.a[7]+2, m.pc); wr16(m.a[7], sr); m.pc = rd32(vec*4); m.cyc += 40; }
static void busFrame(u32 at, int vec) { const u32 sr = getSR(); setSR(sr|0x2000); m.a[7] -= 34; for (int i = 8; i < 34; i += 2) wr16(m.a[7]+i, 0); wr32(m.a[7]+12, at); wr16(m.a[7]+6, 0xF000|vec*4); wr32(m.a[7]+2, m.pc); wr16(m.a[7], sr); m.pc = rd32(vec*4); m.cyc += 158; }
#define M68_TABLES
#include "m68k.inc"
#undef M68_TABLES
#define V m.v
#define C m.c
#define XF m.x
#define statusOf getSR
#define setStatusTo setSR
static __attribute__((noinline)) u32 bcdOf(u32 a, u32 b, bool minus) { u32 q; a &= 255; b &= 255; if (!minus) { const u32 l = (a&15)+(b&15)+m.x; q = (a&0xF0)+(b&0xF0)+l; if (l > 9) q += 6; m.c = m.x = q > 0x9F; if (q > 0x9F) q -= 0xA0; } else { const s32 l = (s32)(a&15)-(s32)(b&15)-(s32)m.x; s32 v = (s32)(a&0xF0)-(s32)(b&0xF0)+l; if (l < 0) v -= 6; m.c = m.x = v < 0; if (v < 0) v += 0xA0; q = v; } return q&255; }
static inline u32 asOver(u32 e, u32 g, u32 bits) { if (g >= bits) return e ? ~0u : 0; return (u32)((s32)e>>(31-g))+1 > 1 ? ~0u : 0; }
#define AFTER_ do { if (fault) goto faulted; if (irqLevel > m.imask && left > 0 && !m.again) { m.again = left; left = 0; } } while (0) // after a device: is there nothing at that address, or does it want something at once?
#define PAGE_(a, t) const u32 a_ = (a); u8* const p_ = a_ < (t) ? area[a_>>19] : NULL
#define Rb(d, a) do { PAGE_(a, 0x800000); if (__builtin_expect(p_ != NULL, 1)) d = p_[a_&0x7FFFF]; else { d = ioR8(a_); AFTER_; } } while (0)
#define Rw(d, a) do { PAGE_(a, 0x800000); if (__builtin_expect(p_ != NULL, 1)) d = g16(p_+(a_&0x7FFFE)); else { d = ioR16(a_); AFTER_; } } while (0)
#define Rl(d, a) do { PAGE_(a, 0x800000); if (__builtin_expect(p_ != NULL, 1)) d = LOAD32(p_+(a_&0x7FFFE)); else { d = ioR16(a_)<<16; AFTER_; d |= ioR16(a_+2); AFTER_; } } while (0)
#define Wb(a, d) do { const u32 b_ = (a), e_ = (d); PAGE_(b_, 0x400000); if (__builtin_expect(p_ != NULL, 1)) p_[a_&0x7FFFF] = e_; else { ioW8(a_, e_&255); AFTER_; } } while (0)
#define Ww(a, d) do { const u32 b_ = (a), e_ = (d); PAGE_(b_, 0x400000); if (__builtin_expect(p_ != NULL, 1)) s16_(p_+(a_&0x7FFFE), e_); else { ioW16(a_, e_&0xFFFF); AFTER_; } } while (0)
#define Wl(a, d) do { const u32 b_ = (a), e_ = (d); PAGE_(b_, 0x400000); if (__builtin_expect(p_ != NULL, 1)) STORE32(p_+(a_&0x7FFFE), e_); else { ioW16(a_, e_>>16); AFTER_; ioW16(a_+2, e_&0xFFFF); AFTER_; } } while (0)
// the four bytes after the end of a plane belong to nobody but us (each plane is made 4 bytes longer), so that a long word at its very end harms nothing
static inline u32 LOAD32(const u8* p) { u32 v; memcpy(&v, p, 4); return __builtin_bswap32(v); } static inline void STORE32(u8* p, u32 v) { v = __builtin_bswap32(v); memcpy(p, &v, 4); }
#define Pw Rw
#define Pb Rb
#define Pl Rl
#define LOW1(x, v) (*(u8*)&(x) = (u8)(v))
#define LOW2(x, v) (*(u16*)(void*)&(x) = (u16)(v))
#define X16 ((u32)__builtin_bswap16(*(ip++)))
#define X16now (__builtin_bswap16(*ip))
#define HERE ((u32)((const u8*)ip-base))
#define IDX(b) do { const u32 b2_ = (b), x_ = X16; s32 i_ = r[x_>>12]; if (!(x_&0x800)) i_ = (s16)i_; a = b2_+(s8)x_+i_; } while (0)
static u16* kind68; // for every instruction word where its routine is
#ifdef COUNT68
static u32 count68[2000];
#define COUNT_ count68[kind[w]]++;
#else
#define COUNT_
#endif
#ifdef __arm__
#define NEXT do { w = __builtin_bswap16(*ip++); goto *(void*)((const u8*)&&H_none+(kind[w]<<2)); } while (0) // 16 bits, in steps of 4: 256 KB. The routines are a little more than that; the ones the game was never seen to use lie at the end (order68.cjs) and are reached through H_far
#else
#define NEXT do { w = __builtin_bswap16(*ip++); COUNT_ goto *label[kind[w]]; } while (0)
#endif
#define HOP(d) do { ip = (const u16*)(const void*)((const u8*)ip+(s32)(d)); if (left <= 0) goto out; NEXT; } while (0)
// "tst d(An)" and back to it: the program waits for something that only an interrupt can change, in the menu with 92 of 100 instructions. What is left of the time goes by at once
#define WAITS if ((s8)w == -6 && left > 0) { const u32 o_ = __builtin_bswap16(ip[-3]); if ((o_&0xFF38) == 0x4A28 && (o_&0xC0) != 0xC0 && (a>>19 == 0 || a>>19 == 4)) left = 0; }
#define GO(t_) do { const u32 g_ = (t_); const u8* const h_ = g_ < 0x800000 ? area[g_>>19] : NULL; if (__builtin_expect(!h_ || (g_&1), 0)) { m.pc = g_; goto lost; } base = h_-(g_&~0x7FFFFu); ip = (const u16*)(const void*)(base+g_); if (left <= 0) goto out; NEXT; } while (0)
#define GOI(t_) do { const u32 g2_ = (t_); if (irqLevel > m.imask && !m.again) { m.again = left; left = 0; } GO(g2_); } while (0)
#define FLAGSOUT do { m.n = n; m.z = z; } while (0)
#define FLAGSIN do { n = m.n; z = m.z; } while (0)
#define CHECKINT if (irqLevel > m.imask && !m.again) { m.again = left; left = 0; goto out; }
#define TRAP(v_) do { FLAGSOUT; m.pc = HERE; m.cyc = -left; trap68(v_); left = -m.cyc; FLAGSIN; GO(m.pc); } while (0)
#define BCD(d_, s_, m_) do { t = bcdOf(d_, s_, m_); n = (s32)(t<<24); if (t) z = 1; } while (0)
static __attribute__((noinline)) int routineOf(u32 op) { u32 o = 0; for (int i = 0; i < M68_RUNS; i++) { o += m68Runs[i][0]; if (op < o) return m68Runs[i][1]; } return 0; } static u32 farOnes; // so many instruction words of 65536 have to take the detour
static __attribute__((noinline, aligned(32), optimize("O2", "no-gcse", "no-crossjumping"))) const void* const* core68(bool ask) { // ask: only wants to know where the routines are
	static const void* const label[] = {
	#define M68_LABELS
	#include "m68k.inc"
	#undef M68_LABELS
	}; if (ask) return label; const u16* const kind = kind68; const u8* base; const u16* ip; u32* const r = m.r; s32 left = -m.cyc, n = m.n; u32 z = m.z, w, a = 0, t; GO(m.pc);
	H_none: H_idle: m.pc = HERE; ill68 = w<<16|(m.pc&0xFFFF); TRAP(4);
#ifdef __arm__
	H_far: goto *(void*)label[routineOf(w)];
#endif
	H_busy: { FLAGSOUT; m.pc = HERE; m.cyc = -left; if (!facesCall(w&15)) { ill68 = w<<16; trap68(10); } left = -m.cyc; FLAGSIN; GO(m.pc); } // our own calls out of the program of the game
	H_exit: goto out;
	#include "m68k.inc"
	faulted: fault = 0; FLAGSOUT; m.pc = HERE; m.cyc = -left; busFrame(faultAt, 2); left = -m.cyc; FLAGSIN; GO(m.pc);
	out: m.pc = HERE; lost: m.cyc = -left; FLAGSOUT; return NULL; }
#undef V
#undef C
#undef XF
static bool codeMake(void) { // the table of instruction words
	const void* const* label = core68(true); u32 o = 0; if (!kind68) return false; farOnes = 0; for (int i = 0; i < M68_RUNS; i++) for (int k = 0; k < m68Runs[i][0]; k++) { const int h = o >= 0xA0E0 && o < 0xA0F0 ? M68_KINDS+2 : m68Runs[i][1];
#ifdef __arm__
			s32 q = (const u8*)label[h]-(const u8*)label[0]; if (q < 0 || q>>2 > 0xFFFF) { q = (const u8*)label[M68_KINDS+3]-(const u8*)label[0]; farOnes++; if (q < 0 || q>>2 > 0xFFFF) return false; } kind68[o++] = q>>2; }
#else
			(void)label; kind68[o++] = h; }
#endif
	return true; }
static void irqTaken(void); static u32 runs68;
static void run68(void) { while (m.cyc < 0) { if (irqLevel > m.imask) irqTaken(); if (m.stopped) { m.cyc = 0; return; } runs68++; if (m.pc&1) busFrame(m.pc, 3); else if (m.pc >= 0x800000 || !area[m.pc>>19]) { ill68 = m.pc; busFrame(m.pc, 2); } m.again = 0; core68(false); if (m.again) { m.cyc = -m.again; m.again = 0; } } }
static void sub68(u32 till) { const s32 was = m.cyc; const int lv = irqLevel; irqLevel = 0; for (int i = 0; i < 400 && m.pc != till; i++) { m.cyc = -2000; core68(false); if (m.pc&1) break; } irqLevel = lv; m.cyc = was; } // runs until it comes to that place, which is in nobody's memory
