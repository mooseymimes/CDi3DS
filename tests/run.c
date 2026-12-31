// The CD-i on a PC, without a window: for trying changes to source/core. Build and use: see run.sh
// run DISC BIOS|- PICTURES "SCRIPT" FOLDER EVERY    DISC: a raw .bin (with its BIOS) or a packed .cdi (then - for the BIOS). Every EVERY-th picture is saved in FOLDER as p00000.ppm.
// SCRIPT: "150:s 156: 700:r" = from that picture on (60 a second) these are held: l r u d, j(ump), s(word), i(tem), t: list of things, f(ast)
#define PC
#include "../source/core/cdi.inc"
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include "../source/core/unzip.inc"
#include "../source/core/pack.inc"
static int picture; static double loud; static u32 pairs, sectors, backed; static u32 sum = 2166136261u;
int pcSpeak; void pcTell(const char* f, ...) { (void)f; }
void cdiSay(const char* f, ...) { va_list v; va_start(v, f); printf("[%d] ", picture); vprintf(f, v); printf("\n"); va_end(v); }
void cdiAhead(u32 lba) { (void)lba; }
void cdiSoundStop(void) {}
void cdiSound(const s16* p, int n, int rate, int level[4]) { (void)rate; (void)level; for (int i = 0; i < n*2; i++) { loud += (double)p[i]*p[i]; sum = (sum^(u16)p[i])*16777619u; } pairs += n; }
int cdiSector(u32 l, u8* s) { static u8 rec[PK_PER*PK_REC]; static u32 has = ~0u; if (l >= pk.sectors) return 0; if (has != l/PK_PER) { has = ~0u; if (!packBlock(l/PK_PER, rec)) return 0; has = l/PK_PER; } packSector(rec+l%PK_PER*PK_REC, l, s); sectors++; return 1; }
int main(int n, char** a) {
	if (n < 7) { printf("run DISC BIOS|- PICTURES SCRIPT FOLDER EVERY\n"); return 1; } u32 size = 0; FILE* f = pkFile(a[1], &size); static u8 rom[PK_ROM], planeA[0x80004], planeB[0x80004], keep[0x2000]; if (!f) { printf("no disc\n"); return 1; }
	if (packHead(f, size)) pk.f = f; else { if (size%PK_RAW) { printf("this is no raw disc\n"); return 1; } pk.f = f; pk.raw = true; pk.sectors = size/PK_RAW; pk.blocks = (pk.sectors+PK_PER-1)/PK_PER; u32 k = 0; if (!(pk.rom = pkFile(a[2], &k)) || k != PK_ROM) { printf("no BIOS of 512 KB\n"); return 1; } }
	if (!packList() || !packRom(rom)) { printf("does not read\n"); return 1; } memset(keep, 0xFF, sizeof keep); if (!cdiStart(rom, planeA, planeB, keep)) { printf("does not start\n"); return 1; }
	const char* s = a[4]; u32 held = 0; const int every = atoi(a[6]); cdiSee = 1;
	for (picture = 0; picture < atoi(a[3]); picture++) {
		for (;;) { while (*s == ' ') s++; if (!*s || atoi(s) > picture) break; s += strspn(s, "0123456789:"); held = 0; for (; *s && *s != ' '; s++) { static const char k[] = "lrudjsitf"; static const u32 v[] = { H_LEFT, H_RIGHT, H_UP, H_DOWN, H_JUMP, H_SWORD, H_ITEM, H_LIST, H_FAST }; const char* q = strchr(k, *s); if (q) held |= v[q-k]; } }
		facesHold(held); cdiPicture(); for (int y = 0; y < CDI_H; y += 7) for (int x = 0; x < CDI_W; x += 5) sum = (sum^cdiShown[y][x])*16777619u; backed += backTone[vid.back] != 0;
		if (every && picture%every == 0) { char b[300]; snprintf(b, sizeof b, "%s/p%05d.ppm", a[5], picture); FILE* o = fopen(b, "wb"); if (o) { fprintf(o, "P6 %d %d 255\n", CDI_W, CDI_H); for (int y = 0; y < CDI_H; y++) for (int x = 0; x < CDI_W; x++) { const u8 c[3] = { cdiShown[y][x]>>16, cdiShown[y][x]>>8, cdiShown[y][x] }; fwrite(c, 1, 3, o); } fclose(o); } } }
	printf("%d pictures, %u sectors, %.1f s of sound, loudness %.0f, %u pictures with a backdrop colour, sum %08x\n", picture, sectors, pairs/37800., pairs ? sqrt(loud/pairs/2) : 0., backed, sum); packClose(); return 0; }
