// CDi3DS: plays two games for the Philips CD-i on a Nintendo 3DS, from the player's own discs and BIOS. This file: starting up, choosing a game, and the loop.
#include "machine.h"
#include <malloc.h>
Stats stats; static C3D_RenderTarget* eye_[2]; C3D_RenderTarget* sceneEye(int i) { return eye_[i]; }
u32 heapFree(void) { extern u32 __ctru_heap_size; const struct mallinfo m = mallinfo(); return __ctru_heap_size-m.arena+m.fordblks; }
bool memoryShort(const char* why) { return why && !strcmp(why, "Not enough memory"); }
bool coreTake(int percent) { static int was = -1; if (was < 0) { u32 n = 0; was = R_SUCCEEDED(APT_GetAppCpuTimeLimit(&n)) && n >= 5 && n <= 80 ? n : 5; } return R_SUCCEEDED(APT_SetAppCpuTimeLimit(percent ? percent : was)); }
static bool eyesInit(void) {
	const u32 fl = GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);
	for (int i = 0; i < 2; i++) { if (!(eye_[i] = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1))) return false; C3D_RenderTargetSetOutput(eye_[i], GFX_TOP, i ? GFX_RIGHT : GFX_LEFT, fl); } return true; }
static float slider; static int game = -1, at; static const char* why[2]; // game: which one is in the drive, -1: none
static void look(void) { uiWait("Looking for your files"); for (int k = 0; k < 2; k++) why[k] = facesOnCard(k); if (why[at] && !why[!at]) at = !at; uiAgain(); }
static void draw(void) { // the top screen
	const int eyes = slider > .02f ? 2 : 1; const bool shown = facesDrawn(); if (!shown) coverStep(game >= 0 && facesState() != FAC_BROKEN); pipeHurry = facesPlays(); pipeBegin(); if (shown) facesPrepare(eyes == 1 ? 0 : slider);
	for (int i = 0; i < eyes; i++) { const float e = eyes == 1 ? 0 : i ? slider : -slider; if (shown) facesEye(i, e); else coverEye(i, e); } pipeEnd(); facesSent(); }
#ifdef LOG
static void note(void) { static int n, lines; if (++n%300 || lines > 400) return; const char* s = facesSays(); if (!s) return; FILE* f = fopen(FOLDER "log.txt", lines++ ? "a" : "w"); if (f) { fprintf(f, "%s", s); fclose(f); } } // every ten seconds
#else
static void note(void) {}
#endif
#ifdef CAPTURE
#include "capture.inc"
#else
#define CAPTURED(held, down, cp, t, touched)
#endif
int main(void) {
#ifdef BALLAST // test builds in the emulator, which gives more memory than an Old 3DS
	static void* volatile ballast; ballast = malloc(BALLAST*1024u);
#endif
	osSetSpeedupEnable(true); gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false); gfxSet3D(true); gfxSetDoubleBuffering(GFX_BOTTOM, false); C3D_Init(0x100000); pipeInit(); C3D_FrameRate(30); uiInit();
	if (!eyesInit() || !coverInit()) { uiWait("Not enough memory. START: quit"); while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gspWaitForVBlank(); } pipeExit(); C3D_Fini(); gfxExit(); return 1; }
	const bool sound = R_SUCCEEDED(ndspInit()); if (sound) ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	uiWait("One moment"); facesOpen(); bool quit = false; int begun = 0; // the first round shows the title, the second looks for the files
	while (!quit && aptMainLoop()) {
		hidScanInput(); u32 held = hidKeysHeld(), down = hidKeysDown(); circlePosition cp; hidCircleRead(&cp); touchPosition t; hidTouchRead(&t); bool touched = down & KEY_TOUCH; slider = osGet3DSliderState(); if (begun < 2) { if (begun++) look(); draw(); continue; } CAPTURED(held, down, cp, t, touched);
		if (game < 0) { // choosing
			if (down & (KEY_UP|KEY_DOWN)) at = !at; int go = down & KEY_A ? at : touched ? uiChooseTouch(t.px, t.py) : -1; if (down & KEY_Y) look(); else if (down & KEY_START) quit = true;
			if (go >= 0) { at = go; if (!why[go]) { game = go; uiAgain(); } } if (game < 0) uiChoose(at, why); }
		if (game >= 0) {
			facesPad(held, down, cp.dx, cp.dy); bool leave = uiPlayKeys(down); if (touched && uiPlayTouch(t.px, t.py)) leave = true;
			if (leave) { pipeWait(); facesAway(); game = -1; pipeHurry = false; look(); } else { facesTick(1, game); uiPlay(); } }
		draw(); note(); }
	pipeWait(); facesClose(); coverExit(); if (sound) ndspExit(); pipeExit(); C3D_Fini(); gfxExit(); return 0; }
