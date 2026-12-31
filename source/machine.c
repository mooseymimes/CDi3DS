// The 3DS side of the player: memory, reading the disc, saving, sound, and what is done for every picture.
// The CD-i itself is in core/: cdi.inc its memory and clock, m68fast.inc its processor, video.inc and planes.inc its two pictures, disc.inc the drive and the sound, helper.inc the pointer. hand.inc gives the games controls that do what one means, depth.inc makes real depth out of the two flat pictures, pica.inc draws them.
// Two sixtieths of a second of the machine and one picture for both eyes have to fit into a thirtieth of a second on an Old 3DS. The second core reads the disc ahead.
#include <malloc.h>
#include <stdarg.h>
#include <dirent.h>
#include <strings.h>
#include "common.h"
#include "machine.h"
#include "picture_shbin.h"
#include "core/cdi.inc"
#include "core/unzip.inc"
#include "core/pack.inc"
#define MS(t) ((float)((double)(t)*1000/SYSCLOCK_ARM11))
const char* facesWhy = ""; static char whyText[60]; static int phase; static int disc_; /* which of the two games is in the drive */ static bool ready, plays, shared_, skip_, drew, paused; static u32 pad; static int cx_, cy_, listFor;
static char memo[1200]; static int memoN; static void say(const char* f, ...) { if (memoN > (int)sizeof memo-120) return; va_list a; va_start(a, f); memoN += vsnprintf(memo+memoN, sizeof memo-memoN, f, a); va_end(a); if (memoN > (int)sizeof memo-1) memoN = sizeof memo-1; }
void cdiSay(const char* f, ...) { char b[160]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); say("%s\n", b); }
// ---------------------------------------------------------------- memory. All of it is taken and given back by the main thread
enum { PAGE = 512*256*4, ROWS = 512*240*4, PIECES = SLABS+96, CORNERS = PIECES*4+4, BLOCKS = 24, SOUNDS = 14, SOUND_N = 18*28*8 }; typedef struct { s16 x, y, s, m; u8 r, g, b, i; s16 u, v; } TV; // place in 1/16 dots; how far to the side, 1/256 dots; colour; place in the page
static u8 *planeA, *planeB, *rom, *last_, *lastWas, *ringD; static u32* pageD[2][2]; static TV* cornerD[2]; static u16* quadIx; static s16* soundD;
static struct { void* p; bool shared; } got[24]; static int gotN; static u32 inHeap, inShared, biggest;
static void* claim(u32 n, bool sh, u32 spare) { // sh: the memory that the graphics and sound chips can read too. spare: what has to stay free
	if (gotN == (int)(sizeof got/sizeof *got)) return NULL; void* p = NULL; if (sh) { if (linearSpaceFree() > n+spare) p = linearMemAlign(n, 128); } else if (heapFree() > n+spare) p = memalign(32, n);
	if (p) { got[gotN].p = p; got[gotN++].shared = sh; *(sh ? &inShared : &inHeap) += n; if (n > biggest) biggest = n; } return p; }
static void saveWait(void); static void giveAll(void) { saveWait(); while (gotN) { gotN--; if (got[gotN].shared) linearFree(got[gotN].p); else free(got[gotN].p); } inHeap = inShared = 0; planeA = planeB = rom = last_ = lastWas = ringD = NULL; kind68 = NULL; memset(pageD, 0, sizeof pageD); cornerD[0] = cornerD[1] = NULL; quadIx = NULL; soundD = NULL; }
enum { HEAP_LEFT = 900000, SHARED_LEFT = 1000000 }; static void* either(u32 n) { void* p = claim(n, false, HEAP_LEFT); return p ? p : claim(n, true, SHARED_LEFT); }
static bool rooms(void) { // what the graphics chip needs first, as only one kind of memory will do for it
	#define NEED(p, e) if (!((p) = (e))) return false
	biggest = 0; for (int i = 0; i < 4; i++) NEED(pageD[i>>1][i&1], claim(PAGE, true, SHARED_LEFT)); for (int i = 0; i < 2; i++) NEED(cornerD[i], claim(CORNERS*2*sizeof(TV), true, SHARED_LEFT)); NEED(quadIx, claim(CORNERS/4*6*2, true, SHARED_LEFT)); NEED(soundD, claim(SOUNDS*SOUND_N*4, true, SHARED_LEFT));
	NEED(planeA, either(0x80004)); NEED(planeB, either(0x80004)); NEED(rom, either(0x80004)); NEED(kind68, either(0x20000)); NEED(last_, either(0x2000)); NEED(lastWas, either(0x2000)); NEED(ringD, either(BLOCKS*PK_PER*PK_REC)); return true; }
// ---------------------------------------------------------------- the disc: a ring of blocks in memory, always filled from the place where the machine reads; a thread of its own does it. The machine waits for nothing: what is not there yet comes a little later
enum { NOBLOCK = ~0u }; static struct { LightLock lock; LightEvent go; Thread th; volatile bool quit, bad; volatile u32 want; u32 has[BLOCKS]; u32 blocks, late, jumps; u64 busy; } drive;
#ifdef LOG
int facesCard; /* only for testing: so many ms for a block and seven times that after a jump, as from a slow card */
#define CARD if (facesCard) { static u32 b_; svcSleepThread(facesCard*1000000ll*(b == b_+1 ? 1 : 7)); b_ = b; }
#else
#define CARD
#endif
static void driveRun(void* x) { (void)x; while (!drive.quit) { LightEvent_Wait(&drive.go); for (;;) { if (drive.quit) return; u32 b = NOBLOCK; LightLock_Lock(&drive.lock); const u32 w = drive.want; if (w != NOBLOCK) for (u32 i = 0; i < BLOCKS-2 && w+i < pk.blocks; i++) if (drive.has[(w+i)%BLOCKS] != w+i) { b = w+i; drive.has[b%BLOCKS] = NOBLOCK; break; } LightLock_Unlock(&drive.lock); if (b == NOBLOCK) break;
		const u64 t = svcGetSystemTick(); CARD bool ok = false; for (int k = 0; k < 3 && !ok && !drive.quit; k++) ok = packBlock(b, ringD+b%BLOCKS*PK_PER*PK_REC); drive.busy += svcGetSystemTick()-t; drive.blocks++; if (!ok) { memset(ringD+b%BLOCKS*PK_PER*PK_REC, 0, PK_PER*PK_REC); drive.bad = true; } LightLock_Lock(&drive.lock); drive.has[b%BLOCKS] = b; LightLock_Unlock(&drive.lock); } } }
void cdiAhead(u32 lba) { if (lba >= pk.sectors) return; const u32 b = lba/PK_PER; bool wake = false; LightLock_Lock(&drive.lock); if (drive.want != b) { if (drive.want == NOBLOCK || b < drive.want || b > drive.want+2) drive.jumps++; drive.want = b; wake = true; } LightLock_Unlock(&drive.lock); if (wake) LightEvent_Signal(&drive.go); } // the arm is on its way there: the card may begin already
static bool quiet_; static u64 quietTill; // it runs ahead, unseen and unheard; until when it may wait for the card
int cdiSector(u32 lba, u8* to) { if (lba >= pk.sectors) return 0; const u32 b = lba/PK_PER; int r = -1; bool wake = false; LightLock_Lock(&drive.lock); if (drive.want != b) { if (drive.want == NOBLOCK || b < drive.want || b > drive.want+2) drive.jumps++; drive.want = b; wake = true; } if (drive.has[b%BLOCKS] == b) { packSector(ringD+b%BLOCKS*PK_PER*PK_REC+lba%PK_PER*PK_REC, lba, to); r = 1; } LightLock_Unlock(&drive.lock); if (wake) LightEvent_Signal(&drive.go);
	while (r < 0 && quiet_ && !drive.bad && svcGetSystemTick() < quietTill) { svcSleepThread(1000000); LightLock_Lock(&drive.lock); if (drive.has[b%BLOCKS] == b) { packSector(ringD+b%BLOCKS*PK_PER*PK_REC+lba%PK_PER*PK_REC, lba, to); r = 1; } LightLock_Unlock(&drive.lock); } // nobody watches: then the machine waits for the card, but not for one that fails, and at most a second for each picture of ours, or the buttons would be dead for too long
	if (r < 0) drive.late++; return r; }
static void driveStop(void) { if (!drive.th) return; drive.quit = true; LightEvent_Signal(&drive.go); threadJoin(drive.th, U64_MAX); threadFree(drive.th); drive.th = NULL; }
static bool driveStart(void) { memset(&drive, 0, sizeof drive); LightLock_Init(&drive.lock); LightEvent_Init(&drive.go, RESET_ONESHOT); drive.want = NOBLOCK; for (int i = 0; i < BLOCKS; i++) drive.has[i] = NOBLOCK; s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE); return (drive.th = threadCreate(driveRun, NULL, 0x4000, shared_ ? prio-1 : prio+1, shared_ ? 1 : 0, false)) != NULL; }
// ---------------------------------------------------------------- the player's files, and what the machine keeps
static const char *const FILE_ = FOLDER "faces.txt", *const saves[FAC_DISCS] = { FOLDER "faces.sav", FOLDER "gamelon.sav" }, *const packs[FAC_DISCS] = { "faces.cdi", "gamelon.cdi" }; static volatile u32 loaded; static volatile bool loadStop; static Thread reader; static u64 readFrom; static int calm; static bool other_, hasDisc, hasRom;
static bool ends(const char* n, const char* e) { const size_t l = strlen(n), k = strlen(e); return l > k && !strcasecmp(n+l-k, e); }
static bool isOurs(void) { static u8 rec[PK_PER*PK_REC]; static const u32 label[FAC_DISCS] = { 0xB77CF4CD, 0x3D7E8BAC }; if (!packBlock(2, rec) || memcmp(rec+5, "CD-I ", 5)) { other_ = true; return false; } const u32 c = crc32of(rec+4, 2048); if (c != label[disc_] && c != label[!disc_]) other_ = true; /* the other game is not meant here */ return c == label[disc_]; } // the label of the disc, in sector 16
static const char* find(void) { // opens what there is: the packed file, or disc and startup as they are
	packClose(); other_ = hasDisc = hasRom = false; for (int pass = 0; pass < 3; pass++) /* its own name, any packed disc, disc and startup as they are */ { DIR* d = opendir(FOLDER); if (!d) break; for (struct dirent* e; (e = readdir(d)); ) { const char* n = e->d_name; if (n[0] == '.' || strlen(n) > 250 || !(pass == 2 ? ends(n, ".bin") || ends(n, ".rom") : pass ? ends(n, ".cdi") && strcasecmp(n, packs[disc_]) : !strcasecmp(n, packs[disc_]))) continue; char path[320]; snprintf(path, sizeof path, "%s%s", FOLDER, n); u32 size; FILE* f = pkFile(path, &size); if (!f) continue;
			if (pass < 2) { if (packHead(f, size)) { pk.f = f; if (packList() && isOurs()) { closedir(d); return NULL; } packClose(); continue; } } // packList needs memory: "missing" would then be wrong, but nothing else is left either
			else if (!pk.f && size > 300000000u && size%PK_RAW == 0) { pk.f = f; pk.raw = true; pk.sectors = size/PK_RAW; pk.blocks = (pk.sectors+PK_PER-1)/PK_PER; if (packList() && isOurs()) { hasDisc = true; continue; } FILE* r = pk.rom; pk.rom = NULL; packClose(); pk.rom = r; continue; }
			else if (!pk.rom && size == PK_ROM) { u8 h[16]; if (pkRead(f, 0, h, 16) && !h[4] && (h[5]&0xF8) == 0x40) { pk.rom = f; hasRom = true; continue; } } fclose(f); } closedir(d); if (pk.f && pk.rom) return NULL; }
	const char* w = hasDisc ? "The BIOS file is missing" : hasRom ? other_ ? "This disc version is not known" : "The disc is missing" : other_ ? "This disc version is not known" : "No disc and no BIOS file yet"; packClose(); return w; }
static void read_(void* x) { (void)x; const char* why = find(); loaded = 40; if (!why && !loadStop && !packRom(rom)) why = "The BIOS file does not read"; loaded = 100; if (why) facesWhy = why; __atomic_store_n(&phase, why ? FAC_BROKEN : FAC_READ, __ATOMIC_RELEASE); }
static void settings(bool write) { FILE* f = fopen(FILE_, write ? "w" : "r"); if (!f) return; char l[40] = ""; if (write) fprintf(f, "startup %s\ncontrols %s\n", skip_ ? "no" : "yes", facesOld ? "original" : "new"); else while (fgets(l, sizeof l, f)) { if (!strncmp(l, "startup", 7)) skip_ = strstr(l, "no") != NULL; if (!strncmp(l, "controls", 8)) facesOld = strstr(l, "original") != NULL; } fclose(f); }
static Thread saver; static volatile bool saveDone, saveBad; // the card takes its time, now and then a fifth of a second: while one plays a thread of its own writes, and the picture goes on
static void savedIn(void) { saveWait(); saveBad = false; memset(last_, 0xFF, 0x2000); FILE* f = fopen(saves[disc_], "rb"); if (f) { if (fread(last_, 1, 0x2000, f) != 0x2000) memset(last_, 0xFF, 0x2000); fclose(f); } memcpy(lastWas, last_, 0x2000); cdiLastingNew = false; calm = 0; }
static void saver_(void* x) { (void)x; FILE* f = fopen(saves[disc_], "r+b"); if (!f) f = fopen(saves[disc_], "wb"); bool ok = f && fwrite(lastWas, 1, 0x2000, f) == 0x2000; if (f && fclose(f)) ok = false; saveBad = !ok; __atomic_store_n(&saveDone, true, __ATOMIC_RELEASE); }
static void saveWait(void) { if (!saver) return; threadJoin(saver, U64_MAX); threadFree(saver); saver = NULL; }
static void savedOut(bool now_) { cdiLastingNew = false; calm = 0; if (saver && !now_ && !__atomic_load_n(&saveDone, __ATOMIC_ACQUIRE)) { calm = 30; return; } saveWait(); int n = 0; for (int i = 0; i < 0x2000; i++) n += last_[i] != lastWas[i]; if (!n && !saveBad) return; memcpy(lastWas, last_, 0x2000); saveDone = saveBad = false; say("kept: %d bytes of the lasting memory are new%s\n", n, now_ ? "" : ", written in the background"); s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE); if (now_ || !(saver = threadCreate(saver_, NULL, 0x4000, prio+1, -2, false))) saver_(NULL); } // the 8 KB that the CD-i keeps with its battery, and only when they have changed. now_: before the machine is put away
// ---------------------------------------------------------------- sound: every piece the drive unpacks is played behind the one before it. How fast follows from how much is still waiting
#define CHANNEL 23
#define FAC_LOUD .9f
static struct { ndspWaveBuf w[SOUNDS]; bool on, dsp, rest; int at, rate; float pace, mean; u32 gaps, lost, n; u64 seconds; float least; } snd;
static float waiting(void) { u32 n = 0; for (int i = 0; i < SOUNDS; i++) { const u8 s = snd.w[i].status; if (s == NDSP_WBUF_QUEUED) n += snd.w[i].nsamples; else if (s == NDSP_WBUF_PLAYING) { const u32 p = ndspChnGetSamplePos(CHANNEL); n += snd.w[i].nsamples > p ? snd.w[i].nsamples-p : 0; } } return (float)n/snd.rate; } // seconds
#ifdef LOG
static double loudSum; static u32 loudN, emptyN; // only for looking: how loud it was, how many pieces had nothing in them
#define LOUD { bool any = false; for (int i = 0; p && i < n*2 && !any; i += 7) any = to[i] != 0; emptyN += p && !any; } for (int i = 0; p && i < n*2; i += 16) { loudSum += (double)to[i]*to[i]; loudN++; }
#else
#define LOUD
#endif
static bool piece(const s16* p, int n, const int* L) { ndspWaveBuf* w = &snd.w[snd.at]; if (w->status == NDSP_WBUF_QUEUED || w->status == NDSP_WBUF_PLAYING) return false; s16* to = soundD+snd.at*SOUND_N*2; snd.at = (snd.at+1)%SOUNDS; if (!p) memset(to, 0, n*4); else if (L[0] > 250 && L[2] > 250 && L[1]+L[3] == 0) memcpy(to, p, n*4); else for (int i = 0; i < n; i++) { const s32 l = p[i*2], r = p[i*2+1]; to[i*2] = clip16((l*L[0]+r*L[3])>>8); to[i*2+1] = clip16((r*L[2]+l*L[1])>>8); }
	LOUD DSP_FlushDataCache(to, n*4); memset(w, 0, sizeof *w); w->data_vaddr = to; w->nsamples = n; ndspChnWaveBufAdd(CHANNEL, w); return true; }
#ifdef LOG
static u64 lastPiece, tickNow, tickWas; static u32 machineAt, lateWas; extern u32 discTicks; // only for looking: where a pause in the sound comes from
#define GAPPED if (snd.n && lastPiece) say("gap: %.3f s since the piece before, %.3f s of the machine; this tick began %.0f ms ago, the one before %.0f ms earlier; sectors late since then %lu\n", MS(svcGetSystemTick()-lastPiece)/1000, (discTicks-machineAt)/75.f, MS(svcGetSystemTick()-tickNow), MS(tickNow-tickWas), drive.late-lateWas);
#define PIECED lastPiece = svcGetSystemTick(); machineAt = discTicks; lateWas = drive.late;
#else
#define GAPPED
#define PIECED
#endif
void cdiSound(const s16* lr, int n, int rate, int level[4]) { if (!snd.on || quiet_ || snd.rest) return; if (rate != snd.rate) snd.rate = rate; float w = waiting(); if (w < .002f) { GAPPED if (snd.n) snd.gaps++; piece(NULL, rate*9/100, NULL); w = snd.mean = .09f; snd.pace = 1; } if (w < snd.least) snd.least = w; snd.mean += (w-snd.mean)*.12f; /* two pictures are made at once, so what waits goes up and down: only the mean counts */ float k = 1+(snd.mean-.09f)*.25f; k = k < .985f ? .985f : k > 1.02f ? 1.02f : k; snd.pace += (k-snd.pace)*.3f; ndspChnSetRate(CHANNEL, rate*snd.pace); if (!piece(lr, n, level)) snd.lost++; snd.n++; PIECED }
static void soundDrop(void) { if (!snd.dsp) return; ndspChnWaveBufClear(CHANNEL); for (int i = 0; i < SOUNDS; i++) snd.w[i].status = NDSP_WBUF_FREE; snd.n = 0; }
void cdiSoundStop(void) { if (snd.on && !quiet_) soundDrop(); }
static void soundOpen(void) { memset(&snd, 0, sizeof snd); snd.rate = 37800; snd.pace = 1; snd.least = 9; snd.rest = true; if (R_FAILED(ndspInit())) return; snd.dsp = true; ndspChnReset(CHANNEL); ndspChnSetInterp(CHANNEL, NDSP_INTERP_LINEAR); ndspChnSetRate(CHANNEL, snd.rate); ndspChnSetFormat(CHANNEL, NDSP_FORMAT_STEREO_PCM16); float m_[12] = { FAC_LOUD, FAC_LOUD }; ndspChnSetMix(CHANNEL, m_); ndspChnSetPaused(CHANNEL, true); snd.on = true; }
static void soundRest(bool rest) { if (!snd.on || snd.rest == rest) return; snd.rest = rest; ndspChnSetPaused(CHANNEL, rest); }
static void soundClose(void) { if (snd.dsp) { soundDrop(); ndspChnSetPaused(CHANNEL, false); svcSleepThread(12000000); /* what it was playing is no longer read after that */ ndspExit(); } memset(&snd, 0, sizeof snd); }
#include "core/pica.inc"
// ---------------------------------------------------------------- the machine
static void joined(void) { if (reader) { threadJoin(reader, U64_MAX); threadFree(reader); reader = NULL; } }
static void drop(void) { driveStop(); packClose(); soundClose(); drawExit(); giveAll(); if (shared_) coreTake(0); shared_ = false; }
static void broken(const char* why) { snprintf(whyText, sizeof whyText, "%s", why); drop(); facesWhy = whyText; phase = FAC_BROKEN; say("out of order: %s, free %lu + %lu K\n", whyText, heapFree()>>10, linearSpaceFree()>>10); }
static bool anyFile(void) { DIR* d = opendir(FOLDER); bool y = false; if (d) { for (struct dirent* e; !y && (e = readdir(d)); ) y = ends(e->d_name, ".cdi") || ends(e->d_name, ".bin"); closedir(d); } return y; }
static void wake(void) { // not before it is certain that there may be something to read
	if (!anyFile()) { facesWhy = "No disc and no BIOS file yet"; phase = FAC_BROKEN; return; } pipeWait(); say("free %lu + %lu K\n", heapFree()>>10, linearSpaceFree()>>10); if (!rooms()) { broken("Not enough memory"); return; }
	say("%d pieces, %lu + %lu K taken, the largest %lu K, free %lu + %lu K\n", gotN, inHeap>>10, inShared>>10, biggest>>10, heapFree()>>10, linearSpaceFree()>>10); shared_ = coreTake(45); loaded = 0; loadStop = false; facesWhy = ""; readFrom = svcGetSystemTick(); s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE); phase = FAC_READING; if (!(reader = threadCreate(read_, NULL, 0x6000, prio+2, -2, false))) broken("Not enough memory"); }
static u32 pictures, ahead_; static bool hurry_; static void fresh(bool startup) { pictures = ahead_ = 0; hurry_ = !startup; paused = false; listFor = 0; memset(&hand, 0, sizeof hand); cdiStart(rom, planeA, planeB, last_); plStamp[0] = plStamp[1] = ~0u; memset(dyIs, 0, sizeof dyIs); soundDrop(); drew = false; } // switches the machine on
static void begin(void) { joined(); savedIn(); if (!drawInit() || !driveStart()) { broken("Not enough memory"); return; } fresh(!skip_); if (!codeMake()) { broken("The program does not fit"); return; } soundOpen(); phase = FAC_ON; say("read in %.1f s, %s disc, sound %s, second core %s, %lu instruction words take the detour, free %lu + %lu K\n", MS(svcGetSystemTick()-readFrom)/1000, pk.raw ? "raw" : "packed", snd.on ? "on" : "NONE", shared_ ? "yes" : "NO", farOnes, heapFree()>>10, linearSpaceFree()>>10); }
void facesOpen(void) { settings(false); phase = FAC_OFF; plays = false; ready = true; }
void facesClose(void) { facesAway(); ready = false; }
const char* facesOnCard(int k) { if (phase != FAC_OFF) return NULL; const int was = disc_; disc_ = k; const char* const why = find(); packClose(); disc_ = was; return why; } // is game k on the card, with a BIOS file? NULL: yes. Only while nothing runs
bool facesDrawn(void) { return plays && drew; } bool facesSilent(void) { return phase == FAC_ON && !snd.dsp; }
void facesAway(void) { if (phase == FAC_OFF) return; if (phase == FAC_ON) savedOut(true); plays = false; loadStop = true; joined(); pipeWait(); drop(); phase = FAC_OFF; say("put away, free %lu + %lu K\n", heapFree()>>10, linearSpaceFree()>>10); }
int facesState(void) { return __atomic_load_n(&phase, __ATOMIC_ACQUIRE); } int facesDone(void) { return phase == FAC_READING ? (int)loaded : phase == FAC_READ || phase == FAC_ON ? 100 : 0; }
bool facesSkips(void) { return skip_; } bool facesPaused(void) { return paused; } bool facesOldWay(void) { return facesOld; } bool facesHurry(void) { return phase == FAC_ON && hurry_; } unsigned facesHeld(void) { return pad; } bool facesMap(void) { return phase == FAC_ON && !hurry_ && !facesPlaying() && facesScene() == 2; } bool facesStarts(void) { return phase == FAC_ON && !hand.base && !hurry_; } // the startup screen, before the game
static void restart(bool startup) { if (phase != FAC_ON) return; savedOut(true); pipeWait(); fresh(startup); if (plays) soundRest(false); }
int facesHand(void) { return phase == FAC_ON && !hurry_ ? facesThing(-1) : -1; } int facesHas(int k) { return phase == FAC_ON ? facesCount(k) : 0; } const char* facesThingName(int k) { static const char* const n[FAC_DISCS][FAC_THINGS] = { { "Lantern", "Lantern", "Lantern", "Helmet", "Bell", "Fire stone", "Snowball", "Bomb", "Rope", "Glove", "Book", "Bottle", "Canteen" }, { "Lantern", "Magic lantern", "Fairy lantern", "Magic cape", "Flute", "Magic cloak", "Shroud", "Bomb", "Rope", "Power glove", "The wand", "Canteen", "Empty canteen" } }; return k >= 0 && k < FAC_THINGS ? n[disc_][k] : ""; } int facesDisc(void) { return disc_; } const char* facesFile(void) { return packs[disc_]; }
void facesPress(unsigned what) { if (what == FB_AGAIN) restart(true); else if (what == FB_OVER) restart(false); else if (what == FB_SKIP) { skip_ = !skip_; settings(true); } else if (what == FB_OLD) { facesOld = !facesOld; settings(true); } else if (phase != FAC_ON) return; else if (what == FB_PAUSE) { if (!hurry_) paused = !paused; if (plays) soundRest(paused); } else if (what >= FB_THING && what < FB_THING+FAC_THINGS && facesCount(what-FB_THING) > 0) facesThing(what-FB_THING); }
static void nextThing(int way) { int k = facesHand(); if (k < 0) return; if (k > FAC_THINGS) k = way > 0 ? -1 : FAC_THINGS; for (int i = 0; i < FAC_THINGS; i++) { k = (k+way+FAC_THINGS)%FAC_THINGS; if (facesCount(k) > 0) { facesThing(k); return; } } } // L and R: the next thing he owns
void facesPad(unsigned held, unsigned down, int cx, int cy) { enum { BOTH = KEY_START|KEY_SELECT }; static bool gone_; cx_ = cx; cy_ = cy; if ((held&BOTH) == BOTH) gone_ = true; if (!gone_) { if (pad&KEY_START && !(held&KEY_START)) facesPress(FB_PAUSE); if (pad&KEY_SELECT && !(held&KEY_SELECT)) listFor = 3; } if (!(held&BOTH)) gone_ = false; if (down&KEY_L) nextThing(-1); if (down&KEY_R) nextThing(1); pad = held; } // the two count when they are let go, as together they mean getting up
static u32 hands_(void) { const u32 h = pad; u32 p = 0; const int a = abs(cx_), b = abs(cy_); if (a > 45 && a*2 > b) p |= cx_ < 0 ? H_LEFT : H_RIGHT; if (b > 60 && b*2 > a) p |= cy_ > 0 ? H_UP : H_DOWN; if (h&KEY_DLEFT) p |= H_LEFT; if (h&KEY_DRIGHT) p |= H_RIGHT; if (h&KEY_DUP) p |= H_UP; if (h&KEY_DDOWN) p |= H_DOWN; if (h&(KEY_A|KEY_Y)) p |= H_SWORD; if (h&KEY_B) p |= H_JUMP; if (h&KEY_X) p |= H_ITEM; if (listFor) { listFor--; p |= H_LIST; } if (h&KEY_L) p |= H_PREV; if (h&KEY_R) p |= H_NEXT; if (a > 130 || b > 130 || (h&(KEY_L|KEY_R) && facesScene() != 2)) p |= H_FAST; return p; }
#ifdef LOG
static int facesDragWas_; int facesDrag; // 1: slow; 2: slow, and nothing is left out
#endif
static u64 due_; static int blind_; // when this tick should have begun; so many without a picture in a row
static struct { u32 n, blind, late, over, slow, parts; float game, plane, draw, most, gpu, gpuMost, gameMost; u32 runs; u64 last; } say_; static float gameNow, drawNow;
static void ahead(void) { // to the menu of the game without the startup: as fast as it goes, unseen and unheard, with a button now and then
	const u64 t = svcGetSystemTick(); quiet_ = true; quietTill = t+SYSCLOCK_ARM11; cdiSee = 0; cdiDark = true; /* the drive may hurry */ while (hurry_ && MS(svcGetSystemTick()-t) < 27) { facesHold(ahead_ > 320 && ahead_%60 < 3 && hand.menuAge > 30 ? H_SWORD : ahead_ >= 300 && ahead_ < 306 ? H_SWORD : 0); cdiPicture(); pictures++; ahead_++; if ((hand.base && ahead_ > 340 && hand.menuAge < 20) || ahead_ > 6000) hurry_ = false; } quiet_ = false; if (!hurry_) { hand.fresh = hand.now = 0; say("ran ahead for %lu pictures\n", ahead_); } }
#ifdef LOG
#define NEVER_ (facesDrag == 2)
#else
#define NEVER_ false
#endif
void facesTick(float sit, int at) {
	if (!ready) return; const bool here = at >= 0; static int was = -1; const bool step = here && at != was; was = at; if (here && at != disc_) { facesAway(); disc_ = at; say("now it works for %s\n", packs[disc_]); } if (step && facesState() == FAC_BROKEN) { facesAway(); phase = FAC_OFF; } if (here && phase == FAC_OFF) wake(); if (facesState() == FAC_READ) begin(); if (facesState() == FAC_BROKEN && reader) { joined(); char w[60]; snprintf(w, sizeof w, "%s", facesWhy); broken(w); }
	const bool now_ = here && sit > .999f && phase == FAC_ON; if (plays && !now_) { soundRest(true); if (phase == FAC_ON) savedOut(true); } if (now_ && !plays) { if (!paused) soundRest(false); say_.last = 0; } plays = now_; drawNow = 0;
	if (!plays || paused || hurry_) due_ = 0; if (!plays) return; const u64 a = svcGetSystemTick(); const u32 s0 = runs68; gameNow = 0; if (hurry_) { ahead(); if (hurry_) { drew = false; return; } }
	if (!paused) {
#ifdef LOG
		tickWas = tickNow; tickNow = a;
#endif
		// Two pictures of the machine for one of ours. If the console has fallen behind, this time none is drawn: then it catches up, and the sound never runs dry
		{ extern int pipeLate; static int lateWas_; if (!due_ || pipeLate == lateWas_ || a > due_+(u64)(250*CPU_TICKS_PER_MSEC) || due_ > a) due_ = a; lateWas_ = pipeLate; } /* the picture before had to wait for its beat: then nothing is owed */ const bool blind = drew && blind_ < 2 && !NEVER_ && a-due_ > (u64)(25*CPU_TICKS_PER_MSEC); due_ += (u64)(33.43*CPU_TICKS_PER_MSEC); blind_ = blind ? blind_+1 : 0; say_.blind += blind;
		cdiSee = 0; facesHold(hands_()); cdiPicture(); if (!blind) { plNow ^= 1; plPage = plNow; plTo[0] = pageD[plNow][0]; plTo[1] = pageD[plNow][1]; cdiSee = 2; } facesHold(hands_()); cdiPicture(); pictures += 2; if (blind) plNew = false; else { cdiDark = !plBack && planesDark(); depthMake(hand.base ? facesScene() : DP_START); drew = true; }
#ifdef LOG
		if (facesDrag != facesDragWas_) { say("brake %d\n", facesDrag); facesDragWas_ = facesDrag; } if (facesDrag) { const u64 till = a+(u64)((blind ? 22 : 38)*CPU_TICKS_PER_MSEC); while (svcGetSystemTick() < till) ; } /* only for testing: as if the console were too slow */
#endif
		 if (cdiLastingNew) { cdiLastingNew = false; calm = 90; } else if (calm && !--calm) savedOut(false); }
	say_.runs += runs68-s0; say_.parts += slabs; gameNow = MS(svcGetSystemTick()-a); say_.game += gameNow; if (gameNow > say_.gameMost) say_.gameMost = gameNow; }
bool facesPlays(void) { return plays; }
void facesPrepare(float slider) { const u64 a = svcGetSystemTick(); picPrepare(slider); drawNow += MS(svcGetSystemTick()-a); }
void facesEye(int i, float eye) { const u64 a = svcGetSystemTick(); picEye(i, eye); drawNow += MS(svcGetSystemTick()-a); }
void facesSent(void) { if (!plays) return; const u64 now_ = svcGetSystemTick(); say_.draw += drawNow; const float all = gameNow+drawNow; if (all > say_.most) say_.most = all; say_.over += all > 30; say_.gpu += stats.gpuMs; if (stats.gpuMs > say_.gpuMost) say_.gpuMost = stats.gpuMs; say_.n++; if (say_.last && MS(now_-say_.last) > 40) say_.late++; say_.last = now_; }
const char* facesSays(void) { static char s[1900]; int n = 0; s[0] = 0; if (memoN) { n = snprintf(s, sizeof s, "disc machine (%s):\n%s", packs[disc_], memo); memoN = 0; memo[0] = 0; }
	if (say_.n && planeA) { const float k = 1.f/say_.n; snprintf(s+n, sizeof s-n, "       disc machine at %lu%s: %lu pictures, %lu left out, late %lu | game %.2f, %.2f at most, draw %.2f, together at most %.2f, over 30: %lu, chip %.2f, %.2f at most | pieces of depth %.0f, slow lines %lu, runs %.0f | drive: %lu blocks in %.0f ms, %lu jumps, late %lu%s | sound: gaps %lu, lost %lu, least ahead %.3f s, pace %.4f | odd %lX | free %lu + %lu K\n", pictures, hurry_ ? " (runs ahead)" : paused ? " (pause)" : facesPlaying() ? " (play)" : "", say_.n, say_.blind, say_.late, say_.game*k, say_.gameMost, say_.draw*k, say_.most, say_.over, say_.gpu*k, say_.gpuMost, say_.parts*k, plSlow, say_.runs*k, drive.blocks, MS(drive.busy), drive.jumps, drive.late, drive.bad ? ", DOES NOT READ" : "", snd.gaps, snd.lost, snd.least, snd.pace, ill68, heapFree()>>10, linearSpaceFree()>>10);
#ifdef LOG
		if (planeA) n = strlen(s), n += snprintf(s+n, sizeof s-n, "       sound: %lu pieces, empty %lu, loud %.0f, %s, %s, levels %d %d %d %d, chip %s, channel %s\n", snd.n, emptyN, loudN ? sqrt(loudSum/loudN) : 0., dsc.mute ? "MUTE" : "open", dsc.map ? "from memory" : "from the disc", dsc.level[0], dsc.level[1], dsc.level[2], dsc.level[3], dsc.z&0x800 ? "on" : "off", ndspChnIsPaused(CHANNEL) ? "PAUSED" : "runs"); loudSum = 0; loudN = emptyN = 0;
#endif
		memset(&say_, 0, sizeof say_); snd.gaps = snd.lost = 0; snd.least = 9; drive.blocks = drive.jumps = drive.late = 0; drive.busy = 0; plSlow = 0; } return s[0] ? s : NULL; }
