// Lets the CPU list the next frame while the GPU still draws the last one. citro3d waits for the GPU before a frame may
// begin, so on an Old 3DS their times added up (about 10 + 35 ms). Here a finished list moves to a queue of its own and
// citro3d gets a fresh queue and the other half of the command buffer; the wait happens just before the next list is sent.
// The three gxCmdQueue calls below are redirected by the linker (--wrap in build.sh).
#include "common.h"
extern u32 __C3D_Context[]; // citro3d's own state: its queue (5 words), then the command buffer and its size in words
bool __real_gxCmdQueueWait(gxCmdQueue_s* q, s64 timeout); void __real_gxCmdQueueStop(gxCmdQueue_s* q); void __real_gxCmdQueueRun(gxCmdQueue_s* q);
static gxCmdQueue_s busy; static gxCmdEntry_s* spare; static u32* half[2]; static bool ready, begins; static u64 t0; static int flip; static float waited;
#define OWN own
static gxCmdQueue_s* const own = (gxCmdQueue_s*)(void*)__C3D_Context;
#define MS(t) ((float)((double)(t)*1000/SYSCLOCK_ARM11))
gxCmdQueue_s* pipeQueue(void) { return ready ? &busy : OWN; } // what the GPU is working on
bool pipeInit(void) { // right after C3D_Init
	spare = malloc(OWN->maxEntries*sizeof *spare); if (!spare) return false;
	__C3D_Context[6] /= 2; half[0] = (u32*)__C3D_Context[5]; half[1] = half[0]+__C3D_Context[6]; return ready = true;
}
void pipeExit(void) { if (!ready) return; pipeWait(); ready = false; __C3D_Context[5] = (u32)half[0]; } // before C3D_Fini, which frees the buffer
void pipeWait(void) { const u64 t = svcGetSystemTick(); __real_gxCmdQueueWait(pipeQueue(), -1); waited += MS(svcGetSystemTick()-t); } // until the GPU is idle
bool pipeHurry; int pipeLate, pipeLost;
void pipeBegin(void) { // instead of C3D_FrameBegin
	const u64 t = svcGetSystemTick(); begins = ready;
	// citro3d waits for the next beat, 30 a second, even if one went by a moment ago: a picture of 34 ms then lasts 67. In a hurry the next picture begins at once and catches up
	static u32 beat; const u32 c = C3D_FrameCounter(0); const bool behind = pipeHurry && c != beat;
	C3D_FrameBegin(behind ? 0 : C3D_FRAME_SYNCDRAW); begins = false; if (!behind) beat = C3D_FrameCounter(0); else { pipeLate++; beat++; if (c-beat > 2) { beat = c; pipeLost++; } } t0 = svcGetSystemTick(); waited += MS(t0-t);
}
void pipeEnd(void) { // instead of C3D_FrameEnd
	static u64 last; stats.cpuMs = MS(svcGetSystemTick()-t0); pipeWait(); C3D_FrameEnd(0);
	const u64 now = svcGetSystemTick(); stats.frameMs = MS(now-last); stats.busyMs = stats.frameMs-waited; last = now; waited = 0; stats.gpuMs = C3D_GetDrawingTime();
}
bool __wrap_gxCmdQueueWait(gxCmdQueue_s* q, s64 timeout) { return begins || __real_gxCmdQueueWait(q, timeout); }
void __wrap_gxCmdQueueStop(gxCmdQueue_s* q) { if (!begins) __real_gxCmdQueueStop(q); }
void __wrap_gxCmdQueueRun(gxCmdQueue_s* q) {
	if (!ready || q != OWN) { __real_gxCmdQueueRun(q); return; }
	__real_gxCmdQueueWait(&busy, -1); gxCmdEntry_s* e = busy.entries ? busy.entries : spare; busy = *q; // hand over the list and take the empty one
	q->entries = e; q->numEntries = q->curEntry = q->lastEntry = 0; flip ^= 1; __C3D_Context[5] = (u32)half[flip]; __real_gxCmdQueueRun(&busy);
}
