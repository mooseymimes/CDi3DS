// The top screen while no game runs: a disc, drawn here dot by dot, over a dark ground, and the name of the program. Each lies at a depth of its own.
#include "common.h"
#include "picture_shbin.h"
enum { DISC = 256, SIGN_W = 256, SIGN_H = 32, PARTS = 3 }; static C3D_Tex disc, sign; static Corner* corner[2]; static int now; static DVLB_s* dvlb; static shaderProgram_s prog; static int uRowx, uRowy, uTexx, uTexy; static float turn; static bool ready;
static u32* dotOf(C3D_Tex* t, int x, int y) { return (u32*)t->data+((y>>3)*(t->width>>3)+(x>>3))*64+((x&1)|(y&1)<<1|(x&2)<<1|(y&2)<<2|(x&4)<<2|(y&4)<<3); }
static float lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static u32 dye(float r, float g, float b, float a) { a = lim(a, 0, 1); return (u32)(lim(r, 0, 1)*a*255+.5f)<<24|(u32)(lim(g, 0, 1)*a*255+.5f)<<16|(u32)(lim(b, 0, 1)*a*255+.5f)<<8|(u32)(a*255+.5f); } // already multiplied by how solid it is
static void discDraw(void) {
	for (int y = 0; y < DISC; y++) for (int x = 0; x < DISC; x++) {
		const float dx = (x+.5f-DISC/2)/(DISC/2-2.f), dy = (y+.5f-DISC/2)/(DISC/2-2.f), r = sqrtf(dx*dx+dy*dy), w = atan2f(dy, dx), soft = DISC/2-2.f; u32 c = 0;
		if (r < 1.02f) {
			const float out = lim((1-r)*soft, 0, 1), hole = lim((r-.125f)*soft, 0, 1), data = lim((r-.33f)*soft, 0, 1)*lim((.965f-r)*soft, 0, 1);
			float shine = cosf(2*(w+.6f)); shine = shine > 0 ? shine*shine*shine : 0; const float hue = r*7.5f+w, k = .10f+.55f*shine; // the colours of the grooves, strongest in two beams
			const float grey = .58f+.22f*shine, R = grey+k*(.5f*cosf(hue)), G = grey+k*(.5f*cosf(hue-2.094f)), B = grey+k*(.5f*cosf(hue+2.094f)); const float plain = r < .2f ? .42f : r < .33f ? .74f : .50f, see = r < .2f || r > .965f ? .55f : 1;
			c = dye(plain+(R-plain)*data, plain+.02f+(G-plain-.02f)*data, plain+.05f+(B-plain-.05f)*data, out*hole*see); }
		*dotOf(&disc, x, y) = c; } }
static void signDraw(void) { const u8* font = consoleGetDefault()->font.gfx; const char* s = NAME; memset(sign.data, 0, sign.size); const int x0 = (SIGN_W-24*(int)strlen(s))/2; for (int i = 0; s[i]; i++) for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) if (font[(u8)s[i]*8+y/3]&(0x80>>(x/3))) *dotOf(&sign, x0+i*24+x, 4+y) = dye(1, .80f-.012f*y, .46f-.008f*y, 1); }
static bool pic(C3D_Tex* t, int w, int h, GPU_TEXTURE_FILTER_PARAM how) { if (!C3D_TexInit(t, w, h, GPU_RGBA8)) return false; C3D_TexSetFilter(t, how, how); C3D_TexSetFilterMipmap(t, GPU_NEAREST); C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE); return true; }
bool coverInit(void) {
	if (!pic(&disc, DISC, DISC, GPU_LINEAR) || !pic(&sign, SIGN_W, SIGN_H, GPU_LINEAR)) return false; for (int i = 0; i < 2; i++) if (!(corner[i] = linearAlloc(PARTS*6*sizeof(Corner)))) return false;
	if (!(dvlb = DVLB_ParseFile((u32*)picture_shbin, picture_shbin_size))) return false; shaderProgramInit(&prog); shaderProgramSetVsh(&prog, &dvlb->DVLE[0]);
	uRowx = shaderInstanceGetUniformLocation(prog.vertexShader, "rowx"); uRowy = shaderInstanceGetUniformLocation(prog.vertexShader, "rowy"); uTexx = shaderInstanceGetUniformLocation(prog.vertexShader, "texx"); uTexy = shaderInstanceGetUniformLocation(prog.vertexShader, "texy");
	discDraw(); signDraw(); C3D_TexFlush(&disc); C3D_TexFlush(&sign); return ready = true; }
void coverExit(void) { if (!ready) return; ready = false; shaderProgramFree(&prog); DVLB_Free(dvlb); C3D_TexDelete(&disc); C3D_TexDelete(&sign); for (int i = 0; i < 2; i++) linearFree(corner[i]); }
// one part: four corners in dots, how far behind the screen (dots between the eyes, at full depth), colours above and below, size in its picture
static void part(Corner* o, const float p[4][2], float deep, u32 above, u32 below, int tw, int th) { static const u8 q[6] = { 0, 1, 2, 0, 2, 3 }; for (int k = 0; k < 6; k++) { const int i = q[k]; const u32 c = i == 0 || i == 3 ? above : below; o[k] = (Corner){ .x = (s16)lrintf(p[i][0]*16), .y = (s16)lrintf(p[i][1]*16), .s = (s16)(deep*256), .r = c>>16, .g = c>>8, .b = c, .i = 255, .u = i >= 2 ? tw : 0, .v = i == 1 || i == 2 ? th : 0 }; } }
void coverStep(bool turns) { // before the picture is listed
	if (!ready) return; if (turns) turn += .09f; if (turn > 6.2832f) turn -= 6.2832f; now ^= 1; Corner* o = corner[now]; const float cx = 200, cy = 104, R = 82; float d[4][2]; for (int i = 0; i < 4; i++) { static const s8 X[4] = { -1, -1, 1, 1 }, Y[4] = { -1, 1, 1, -1 }; const float s = sinf(turn), c = cosf(turn); d[i][0] = cx+R*(X[i]*c-Y[i]*s); d[i][1] = cy+R*(X[i]*s+Y[i]*c); }
	part(o, (const float[4][2]){ { -20, 0 }, { -20, 240 }, { 420, 240 }, { 420, 0 } }, 7, 0x0A141E, 0x1E3A50, 0, 0); part(o+6, d, 2, 0xFFFFFF, 0xFFFFFF, DISC, DISC); part(o+12, (const float[4][2]){ { 72, 197 }, { 72, 229 }, { 328, 229 }, { 328, 197 } }, -2, 0xFFFFFF, 0xFFFFFF, SIGN_W, SIGN_H);
	GSPGPU_FlushDataCache(o, PARTS*6*sizeof(Corner)); }
static void place(int w, int h) { C3D_FVUnifSet(GPU_VERTEX_SHADER, uTexx, 1.f/w, 0, 0, 0); C3D_FVUnifSet(GPU_VERTEX_SHADER, uTexy, 0, -1.f/h, 0, 1); } // corners count in dots of their picture
static void gap(void) { GPUCMD_AddWrite(GPUREG_FRAMEBUFFER_FLUSH, 1); GPUCMD_AddWrite(GPUREG_FRAMEBUFFER_INVALIDATE, 1); for (int i = 0; i < 8; i++) GPUCMD_AddMaskedWrite(GPUREG_TEXUNIT_CONFIG, 0, 0); } // as in pica.inc
void coverEye(int i, float eye) { // eye: -1 to 1
	C3D_RenderTarget* const t = sceneEye(i); C3D_RenderTargetClear(t, C3D_CLEAR_COLOR, 0x000000FF, 0); C3D_FrameDrawOn(t); if (!ready) return;
	C3D_BindProgram(&prog); C3D_AttrInfo* a = C3D_GetAttrInfo(); AttrInfo_Init(a); AttrInfo_AddLoader(a, 0, GPU_SHORT, 4); AttrInfo_AddLoader(a, 1, GPU_UNSIGNED_BYTE, 4); AttrInfo_AddLoader(a, 2, GPU_SHORT, 2); C3D_BufInfo* b = C3D_GetBufInfo(); BufInfo_Init(b); BufInfo_Add(b, corner[now], sizeof(Corner), 3, 0x210);
	C3D_CullFace(GPU_CULL_NONE); C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); C3D_DepthMap(true, -1.f, 0); C3D_AlphaTest(false, GPU_ALWAYS, 0); C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO); for (int k = 0; k < 6; k++) C3D_TexEnvInit(C3D_GetTexEnv(k));
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uRowx, 0, -1/(120*16.f), 0, 1); C3D_FVUnifSet(GPU_VERTEX_SHADER, uRowy, -1/(200*16.f), 0, -eye/(200*256.f), 1); C3D_SetScissor(GPU_SCISSOR_NORMAL, 0, 0, t->frameBuf.width, t->frameBuf.height);
	place(DISC, DISC); // also for the ground, which has no picture: a value never set is whatever the last program left in the chip, and one that is no number stops a real 3DS. The emulator has zeros there
	C3D_TexEnv* e = C3D_GetTexEnv(0); C3D_TexEnvSrc(e, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR); C3D_TexEnvFunc(e, C3D_Both, GPU_REPLACE); C3D_TexBind(0, &disc); C3D_DrawArrays(GPU_TRIANGLES, 0, 6); gap();
	e = C3D_GetTexEnv(0); /* asked for again: that is how citro3d learns of a change */ C3D_TexEnvInit(e); C3D_TexEnvSrc(e, C3D_Both, GPU_TEXTURE0, GPU_TEXTURE0, GPU_TEXTURE0); C3D_TexEnvFunc(e, C3D_Both, GPU_REPLACE); C3D_DrawArrays(GPU_TRIANGLES, 6, 6); gap();
	C3D_TexBind(0, &sign); place(SIGN_W, SIGN_H); C3D_DrawArrays(GPU_TRIANGLES, 12, 6); gap(); C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO); }
