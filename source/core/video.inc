// The video chip: two planes, each with a list that is read once a picture and one that is read after every line. The lists set colours, transparency, order, brightness, cursor.
static struct { u16 csr[2], dcr[2], ddr[2]; u32 vsr[2], dcp[2], dca[2]; u8 stat1, stat2; u32 clut[256]; u8 bank[2]; u32 icm, tcr, por, key[2], mask[2], start[2], curPos, curCtl; u16 cur[16]; u32 region[8], back, hold[2]; u8 wf[2]; int line; u32 pics; u32 stamp; } vid; // stamp: counts what changes the colours
static void irqTell(void);
static void vidIrq(int ch) { vid.stat2 |= ch ? 2 : 4; chip.lirPend |= 0x80; irqTell(); }
static void vidReg(int ch, u32 op, u32 v) {
	if (op < 0xC0) { u32* const q = &vid.clut[vid.bank[ch]*64+op-0x80]; if (*q != (v&0xFCFCFC)) { *q = v&0xFCFCFC; vid.stamp++; } return; }
	if (op < 0xCA && op != 0xC3) vid.stamp++; else if (op == 0xDB || op == 0xDC) vid.stamp += (v&63) != vid.wf[op-0xDB];
	switch (op) {
	case 0xC0: if (!ch) vid.icm = v; break; case 0xC1: if (!ch) vid.tcr = v; break; case 0xC2: if (!ch) vid.por = v&1; break; case 0xC3: vid.bank[ch] = ch ? 2+(v&1) : v&3; break;
	case 0xC4: if (!ch) vid.key[0] = v&0xFCFCFC; break; case 0xC6: if (ch) vid.key[1] = v&0xFCFCFC; break; case 0xC7: if (!ch) vid.mask[0] = v&0xFCFCFC; break; case 0xC9: if (ch) vid.mask[1] = v&0xFCFCFC; break;
	case 0xCA: if (!ch) vid.start[0] = v; break; case 0xCB: if (ch) vid.start[1] = v; break; case 0xCD: if (!ch) vid.curPos = v; break; case 0xCE: if (!ch) vid.curCtl = v; break; case 0xCF: if (!ch) vid.cur[v>>16&15] = v; break;
	case 0xD8: if (!ch) vid.back = v&15; break; case 0xD9: if (!ch) vid.hold[0] = v; break; case 0xDA: if (ch) vid.hold[1] = v; break; case 0xDB: if (!ch) vid.wf[0] = v&63; break; case 0xDC: if (ch) vid.wf[1] = v&63; break;
	default: if (op >= 0xD0 && op < 0xD8) vid.region[op-0xD0] = v; } }
static void vidShape(int ch, u32 v) { vid.ddr[ch] = (vid.ddr[ch]&0xF0FF)|(v&15)<<8; vid.dcr[ch] = (vid.dcr[ch]&0xF7FF)|(v>>4&1)<<11; }
static void vidIca(int ch) { const u8* p = area[ch ? 4 : 0]; u32 a = vid.stat1&0x20 ? 0x404 : 0x400; for (int n = 0; n < 2640; n++) { const u32 c = g32(p+(a&0x7FFFC)), v = c&0xFFFFFF; a += 4;
	switch (c>>28) { case 0: return; case 1: break; case 2: vid.dcp[ch] = v&0x3FFFFC; break; case 3: vid.dcp[ch] = v&0x3FFFFC; return; case 4: a = v&0x7FFFC; break; case 5: vid.vsr[ch] = v&0x3FFFFF; return; case 6: vidIrq(ch); break; case 7: if (c>>24 >= 0x78) vidShape(ch, v); break; default: vidReg(ch, c>>24, v); } } }
static void vidDca(int ch) { const u8* p = area[ch ? 4 : 0]; u32 a = vid.dca[ch]; const u32 next = a+64; for (int n = 0; n < 16; n++) { const u32 c = g32(p+(a&0x7FFFC)), v = c&0xFFFFFF; a += 4;
	switch (c>>28) { case 0: goto out; case 1: case 2: break; case 3: vid.dcp[ch] = v&0x3FFFFC; vid.dca[ch] = v&0x7FFFC; return; case 4: vid.vsr[ch] = v&0x3FFFFF; break; case 5: vid.vsr[ch] = v&0x3FFFFF; goto out; case 6: vidIrq(ch); break; case 7: if (c>>24 >= 0x78) vidShape(ch, v); break; default: vidReg(ch, c>>24, v); } }
	out: vid.dca[ch] = next; }
static u32 vidRead(u32 r) { // words
	switch (r) { case 0x00: { const u32 v = vid.stat2; vid.stat2 = 0; return v; } case 0x10: return vid.stat1; case 0x02: return vid.dcr[1]; case 0x12: return vid.dcr[0]; case 0x04: return vid.vsr[1]&0xFFFF; case 0x14: return vid.vsr[0]&0xFFFF;
	case 0x08: return vid.ddr[1]; case 0x18: return vid.ddr[0]; case 0x0A: return vid.dca[1]&0xFFFF; case 0x1A: return vid.dca[0]&0xFFFF; } return 0; }
static void vidWrite(u32 r, u32 v) { const int c = r < 0x10; switch (r&15) { case 0: vid.csr[c] = v; break; case 2: vid.dcr[c] = (vid.dcr[c]&0xFF)|(v&0xFF00); break; case 4: vid.vsr[c] = (vid.vsr[c]&0x3F0000)|v; break; case 8: vid.ddr[c] = v; break; case 10: vid.dca[c] = (vid.dca[c]&0x70000)|v; } }
static void shownLine(int y), planesLine(int y); int cdiSee; // what shows the picture: called before the list of the line is read. cdiSee: 1 the original mixing, 2 the planes for the graphics chip, 3 both, 0 nothing
static void vidLine(int line) { // at the end of each line of the 262
	if (!line) { vid.stat1 &= ~0x80; const bool on = vid.dcr[0]&0x8000; for (int c = 1; c >= 0; c--) if (on && vid.dcr[c]&0x200) { vidIca(c); if (vid.dcr[c]&0x100) vid.dca[c] = vid.dcp[c]&0x7FFFC; } }
	if (line >= CDI_FIRST) { vid.stat1 |= 0x80; if (cdiSee == 3) { const u32 v[2] = { vid.vsr[0], vid.vsr[1] }; shownLine(line-CDI_FIRST); vid.vsr[0] = v[0]; vid.vsr[1] = v[1]; planesLine(line-CDI_FIRST); } else if (cdiSee == 2) planesLine(line-CDI_FIRST); else if (cdiSee) shownLine(line-CDI_FIRST); if (vid.dcr[0]&0x8000) for (int c = 1; c >= 0; c--) if ((vid.dcr[c]&0x300) == 0x300) vidDca(c); }
	if (line == CDI_LINES-1) { vid.stat1 ^= 0x20; vid.pics++; } }
