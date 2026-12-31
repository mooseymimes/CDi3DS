// cdi.h: a Philips CD-i 220 without anything of Philips or of a game in it: ROM and disc come from the user's own files.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64; typedef uint64_t u64;
enum { CDI_W = 384, CDI_H = 240, CDI_FIRST = 22, CDI_LINES = 262 };
// what the machine needs from outside
extern int cdiSector(u32 lba, u8* to2352);           // one raw sector of the disc; 0: there is none, -1: not read yet, ask again
void cdiAhead(u32 lba); // it will soon want this one
extern void cdiSound(const s16* lr, int pairs, int rate, int level[4]); // sound as it is unpacked: pairs left/right at 37800 or 18900 a second; level: LL LR RR RL 0..255
extern void cdiSoundStop(void);
extern void cdiSay(const char* f, ...);
// the machine
bool cdiStart(const u8* rom512K, u8* planeA, u8* planeB, u8* lasting8K);  // the planes: 512 KB each
void cdiPicture(void);                               // one sixtieth of a second
void cdiPointer(int dx, int dy, int buttons);         // moved by that much (the whole screen is 768 x 560); buttons 1, 2, 4
void cdiGoOn(bool noDisc);
void cdiKeep(void (*one)(void*, size_t));
extern u32 cdiPlace;                                 // where the program is
extern bool cdiLastingNew;                           // the lasting memory has been written
