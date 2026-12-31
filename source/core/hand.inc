// Better controls for The Faces of Evil and The Wand of Gamelon. The original steers by how far a pointer has moved since the last look, looks only 17 times a second, jumps whenever "up" slips in, and stays crouched until one pushes up.
// Here the game asks us instead: a few of its instructions are replaced in memory by calls (0xA0Ex), after the game has been loaded. All places are offsets in the program "cdi_link" (133780 bytes). Gamelon has the same program under the name "cdi_zelda", only everything in it lies elsewhere: AT and VAR say where.
enum { H_LEFT = 1, H_RIGHT = 2, H_UP = 4, H_DOWN = 8, H_JUMP = 16, H_SWORD = 32, H_ITEM = 64, H_LIST = 128, H_FAST = 256, H_PREV = 512, H_NEXT = 1024 };
static struct { u32 base, seen, look, now, fresh; u32 a5; int goal, goalAge; int age, mapAge, menuAge, jump, playAge, menuDir, menuWait; bool pad, up, list, door; u32 calls; } hand; int facesOld; // facesOld: the original controls
static int which; // 0: The Faces of Evil, 1: The Wand of Gamelon; the program found in memory decides
static const struct { u32 at; u16 was; } callsAt[2][7] = { { { 0xB764, 0x4E56 }, { 0xB8AC, 0x4E56 }, { 0xC46A, 0x422D }, { 0x9D10, 0x4A2D }, { 0x9C74, 0x4A2D }, { 0x13374, 0x7001 }, { 0, 0 } }, { { 0xB892, 0x4E56 }, { 0xB9DA, 0x4E56 }, { 0xC5A4, 0x422D }, { 0x9E9A, 0x4A2D }, { 0x9DFE, 0x4A2D }, { 0x134A0, 0x7001 }, { 0, 0 } } };
#define callAt callsAt[which]
#define AT(link, zelda) (hand.base+(which ? (zelda) : (link)))
static inline u32 VAR(u32 o) { return !which ? o : o < 0x16A0 ? o-2 : o < 0x1EE0 ? o+60 : o < 0x2B80 ? o+66 : o < 0x3000 ? o+68 : o < 0x3600 ? o+162 : o+156; } // a variable, so many bytes below a5: whole stretches have moved together
#define V8(o) rd8(m.a[5]-VAR(o))
#define V32(o) rd32(m.a[5]-VAR(o))
#define W8(o, v) wr8(m.a[5]-VAR(o), v)
#define W32(o, v) wr32(m.a[5]-VAR(o), v)
static bool isGame(u32 a) { const u8* q = area[a>>19]; if (!q || (a&0x7FFFF) > 0x5F000) return false; q += a&0x7FFFF; if (g16(q) != 0x4AFC) return false; const u32 n = g32(q+4), at = g32(q+12); if ((n != 133780 && n != 134464) || at > n-10) return false; if (n == 133780 ? memcmp(q+at, "cdi_link", 8) : memcmp(q+at, "cdi_zelda", 9)) return false; which = n != 133780; return true; }
static void facesLook(void) { // each picture: is the game there?
	if (hand.playAge < 1000) hand.playAge++; if (hand.mapAge < 1000) hand.mapAge++; if (hand.menuAge < 1000) hand.menuAge++; if (hand.base) { if (!isGame(hand.base)) hand.base = 0; return; }
	for (int i = 0; i < 0x2000; i++) { const u32 a = hand.look&0xFFFFF, at = (a>>19)*0x200000+(a&0x7FFFF); hand.look += 16; if (isGame(at)) { hand.seen = at; return; } } }
static void facesRuns(void) { // after every line: does the processor work in the game already? Only then may it be changed. The system checks the sum of a program after loading it, and one that was changed before that is refused: the picture then stays empty
	const u32 at = hand.seen; if (!at || hand.base || m.pc-at >= 134464) return; hand.seen = 0; if (!isGame(at) || m.pc-at >= rd32(at+4)) return; for (int k = 0; callAt[k].at; k++) { const u16 is = rd16(at+callAt[k].at); if (is != callAt[k].was && is != 0xA0E0+k) return; } /* what is left of the place it was loaded to */ hand.base = at; for (int k = 0; callAt[k].at; k++) wr16(at+callAt[k].at, 0xA0E0+k); cdiSay("game at %x", at); }
static u32 guest(u32 pc, u32 arg) { const u32 back = m.pc, sp = m.a[7], keep[4] = { m.d[0], m.d[1], m.a[0], m.a[1] }; m.a[7] -= 4; wr32(m.a[7], arg); m.a[7] -= 4; wr32(m.a[7], 0x7FFFF0); m.pc = pc; sub68(0x7FFFF0); const u32 r = m.d[0]; m.pc = back; m.a[7] = sp; m.d[0] = keep[0]; m.d[1] = keep[1]; m.a[0] = keep[2]; m.a[1] = keep[3]; return r; } // runs a routine of the game with one argument
static void linkA6(void) { m.a[7] -= 4; wr32(m.a[7], m.a[6]); m.a[6] = m.a[7]; m.a[7] += (s32)(s16)f16(); }
static void back_(void) { m.pc = rd32(m.a[7]); m.a[7] += 4; }
static bool facesCall(int k) { // m.pc is behind the call
	if (k > 5) return false; if (!hand.base) for (int g = 0; g < 2 && !hand.base; g++) { const u32 b = m.pc-2-callsAt[g][k].at; if (b < 0x400000 && isGame(b) && which == g) hand.base = b; /* a kept state was just put back */ } if (!hand.base || m.pc != hand.base+callAt[k].at+2) return false; hand.calls++; const u32 h = hand.now|hand.fresh, side = (h&3) == 3 ? hand.now&3 : h&3; const bool demo = facesOld || V8(0x2394) || V8(0x36DC);
	switch (k) {
	case 0: { const u32 to = rd32(m.a[7]+4); const bool play = rd32(m.a[7]) == AT(0x9B9C, 0x9D26); hand.a5 = m.a[5]; if (play) hand.playAge = 0; else hand.menuAge = 0; if (demo) { linkA6(); return true; } u32 dir = 0, bt = 0; hand.up = hand.list = hand.door = false; W32(0x238E, V32(0x2386)); W32(0x2392, V32(0x238A));
		if (play) { const bool low = V8(0x1DEB), air = V8(0x1DF0) || V8(0x1DEF) || V8(0x1DE2), hang = V8(0x1DE9) || V8(0x1DE8), stab = V8(0x1DEC); if (hand.fresh&H_JUMP) hand.jump = 6; else if (hand.jump) hand.jump--;
			if (hang) dir = h&H_UP ? 8 : h&H_DOWN ? 4 : side == 1 ? 6 : side == 2 ? 2 : 0;
			else if (hand.jump && !air && !stab) { if (V8(0x1DED) < 11) W8(0x1DED, 11); dir = low ? 8 : side == 1 ? 7 : side == 2 ? 1 : 8; if (!low) hand.jump = 0; }
			else if (low) dir = h&H_DOWN ? (side == 1 ? 6 : side == 2 ? 2 : 0) : 8;
			else if (h&H_DOWN) { dir = 4; if (V8(0x1DEA) < 11) W8(0x1DEA, 11); }
			else if (h&H_UP) { dir = side == 1 ? 7 : side == 2 ? 1 : 8; hand.up = true; } else dir = side == 1 ? 6 : side == 2 ? 2 : 0;
			if (hand.fresh&H_SWORD || (hand.now&H_SWORD && !stab)) bt = 1; else if (hand.fresh&H_ITEM) bt = 2; else if (hand.fresh&H_LIST) { bt = 2; hand.list = true; } else if (hand.fresh&H_UP && !air && !hang) { bt = 2; hand.door = true; }
			if (bt) W32(0x1E16, 0); }
		else { const u32 d = h&H_UP ? 8 : h&H_DOWN ? 4 : side == 1 ? 6 : side == 2 ? 2 : 0; if (hand.menuWait) hand.menuWait--; if (d != (u32)hand.menuDir) { hand.menuDir = d; hand.menuWait = 0; dir = d; if (d) hand.menuWait = 20; } else if (d && !hand.menuWait) { dir = d; hand.menuWait = 7; } bt = (h&H_SWORD ? 1 : 0)|(h&(H_ITEM|H_JUMP|H_LIST) ? 2 : 0); if (bt == 3) bt = 1; }
		hand.fresh = 0; wr32(to, dir); W32(0x2382, bt); back_(); return true; }
	case 1: { if (demo) { linkA6(); return true; } const u32 a = rd32(m.a[7]+4), d = rd32(a+4); const u32 want = side == 1 ? 7 : side == 2 ? 1 : 0; if (want) { wr32(a+12, 0); wr32(a+4, d == want || d == 8 ? want : 8); wr32(a+8, want); } else { const u32 n = rd32(a+12)+1; wr32(a+12, n); if (n >= 3) { wr32(a+4, 8); wr32(a+12, 0); } } back_(); return true; } // in the air: Link goes where one steers, there and back
	case 2: { m.pc += 2; W8(0x1DEF, 0); if (demo || !hand.up) return true; const u32 s = V32(0x1DA6); if (s != 8 && s != 1 && s != 7) return true; guest(AT(0xD892, 0xD7EA), ~0u); if (!V8(0x1DE9) && !V8(0x1DE8)) W32(0x1DA6, s == 1 ? 2 : s == 7 ? 6 : 0); return true; } // "up" on the pad: only if there is something to climb
	case 3: { m.pc += 2; if (hand.list) { hand.list = false; W8(0x1DEB, 1); } const u32 v = V8(0x1DEB); flagsTst8(v); return true; } // the list of things opens while standing too
	case 5: hand.mapAge = 0; hand.a5 = m.a[5]; hand.fresh &= H_PREV|H_NEXT; m.d[0] = 1; flagsTst8(1); return true; // the map: once each time it looks for the pointer
	default: { m.pc += 2; const u32 v = V8(0x1DB0); if (hand.door && !v) { hand.door = false; W32(0x21BE, 0); W32(0x2382, 0); m.a[7] += 12; m.pc = AT(0x9DFC, 0x9F86); return true; } flagsTst8(v); return true; } } } // "up" at a door opens it, and does nothing else elsewhere
// The map is larger than the screen, and the places one may go to are partly outside of it. The game keeps 16 of them, 18 bytes each: left, top, width, height, number of the place; which ones are open is in a list of its own
static u32 mapWord(int i, int o) { return rd16(hand.a5-VAR(0x3578)+i*18+o); }
static void mapGo(int way) { const int x = rd32(hand.a5-VAR(0x159E))+rd32(hand.a5-VAR(0x2BE6)), y = rd32(hand.a5-VAR(0x15A2))+rd32(hand.a5-VAR(0x2BEA)); int at = -1; s32 near = 1<<30; if (hand.goal) at = hand.goal-1; else for (int i = 0; i < 16; i++) if (rd8(hand.a5-VAR(0x2E02)+i)) { const s32 dx = mapWord(i, 8)+mapWord(i, 12)/2-x, dy = mapWord(i, 10)+mapWord(i, 14)/2-y, d = dx*dx+dy*dy; if (d < near) { near = d; at = i; } }
	if (at < 0) return; for (int k = 1; k < 16; k++) { const int i = (at+way*k+16)&15; if (rd8(hand.a5-VAR(0x2E02)+i) && mapWord(i, 16) != mapWord(at, 16)) { hand.goal = i+1; hand.goalAge = 0; return; } } }
static bool mapGoes(int* dx, int* dy) { // the pointer on its way there; where the screen ends the map moves along
	if (!hand.goal) return false; const int i = hand.goal-1, x = mapWord(i, 8)+mapWord(i, 12)/2-rd32(hand.a5-VAR(0x159E))-rd32(hand.a5-VAR(0x2BE6)), y = mapWord(i, 10)+mapWord(i, 14)/2-rd32(hand.a5-VAR(0x15A2))-rd32(hand.a5-VAR(0x2BEA)); if ((abs(x) < 4 && abs(y) < 4) || ++hand.goalAge > 400) { hand.goal = 0; return false; } const int v = 16; *dx = x*2 > v ? v : x*2 < -v ? -v : x; *dy = y*2 > v ? v : y*2 < -v ? -v : y; return true; }
// what the player holds, once a picture; the pointer of the machine moves along, for everything that is not Link
void facesHold(u32 h) { if (h&~hand.now) { hand.fresh |= h&~hand.now; hand.age = 0; } else if (hand.fresh && ++hand.age > 15) hand.fresh = 0; /* nobody has asked for it: it is not meant for what comes later */ hand.now = h; const bool play = hand.playAge < 30 && !facesOld; const bool map = hand.base && hand.a5 && hand.mapAge < 30 && hand.playAge >= 30 && !facesOld; if (map && hand.fresh&(H_PREV|H_NEXT)) { mapGo(hand.fresh&H_NEXT ? 1 : -1); hand.fresh &= ~(H_PREV|H_NEXT); } if (!map || h&(15|H_SWORD|H_ITEM)) hand.goal = 0; int gx, gy; if (map && mapGoes(&gx, &gy)) { cdiPointer(gx, gy, 0); return; }
	const int v = h&H_FAST ? 9 : 5; const int b = (h&H_SWORD ? 1 : 0)|(h&(H_ITEM|(facesOld ? 0 : H_JUMP|H_LIST)) ? 2 : 0); cdiPointer(play ? 0 : ((h>>1&1)-(int)(h&1))*v, play ? 0 : ((int)(h>>3&1)-(int)(h>>2&1))*v, play ? 0 : b); }
int facesScene(void) { return !hand.base ? 0 : hand.playAge < 30 ? 1 : hand.mapAge < 30 ? 2 : 0; } // as the kinds in depth.inc
static bool facesPlaying(void) { return hand.base && hand.playAge < 30; } static bool facesMenu(void) { return hand.base && hand.menuAge < 30; }
static int facesThing(int set) { if (!facesPlaying()) return -1; if (set >= 0) wr8(hand.a5-VAR(0x27D0), set); return rd8(hand.a5-VAR(0x27D0)); } // what Link has at hand (99: nothing)
static int facesCount(int k) { return !hand.base || !hand.a5 ? 0 : (s16)rd16(hand.a5-VAR(0x2B9A)+k*2); } // how many of it he owns
