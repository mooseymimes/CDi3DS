#pragma once
#include <3ds.h>
#include <citro3d.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#define NAME "CDi3DS"
#define VERSION "0.1"
#define FOLDER "sdmc:/3ds/cdi3ds/" // the player's own files, saves and settings
typedef struct { float gpuMs, cpuMs, frameMs, busyMs; } Stats; extern Stats stats; // busyMs: everything the processor did for a picture, without waiting
typedef struct { s16 x, y, s, m; u8 r, g, b, i; s16 u, v; } Corner; // of the title picture; the same shape as TV in machine.c, for the same shader
// main.c
C3D_RenderTarget* sceneEye(int i);     // the top screen, for the left and the right eye
u32 heapFree(void);                    // ordinary memory, as opposed to linearSpaceFree
bool coreTake(int percent);            // what the program may have of the second core; 0: as it was in the beginning
bool memoryShort(const char* why);
// pipe.c: listing a picture while the last one is still being drawn
bool pipeInit(void); void pipeExit(void); void pipeBegin(void); void pipeEnd(void); void pipeWait(void); extern bool pipeHurry; extern int pipeLate, pipeLost;
// cover.c: the top screen while no game runs
bool coverInit(void); void coverExit(void); void coverStep(bool turns); void coverEye(int i, float eye);
// ui.c: the lower screen
void uiInit(void); void uiAgain(void); // uiAgain: draw all of it anew
void uiWait(const char* text);
void uiChoose(int at, const char* const why[2]); // at: the marked one; why: what a game lacks, NULL: it can be played
int uiChooseTouch(int x, int y);       // 0, 1: a game; -1: nothing
void uiPlay(void);                     // while a game is in the drive
bool uiPlayKeys(u32 down); bool uiPlayTouch(int x, int y); // true: the player wants to leave the game
