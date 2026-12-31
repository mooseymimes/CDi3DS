#pragma once
// One Philips CD-i with its startup screen, and one of two games of 1993: Link: The Faces of Evil or Zelda: The Wand of Gamelon. BIOS and discs are read from the player's own files. See machine.c.
#include "common.h"
enum { FAC_LINK, FAC_ZELDA, FAC_DISCS };
void facesOpen(void); void facesClose(void);
const char* facesOnCard(int k);          // is game k on the card, with a BIOS file? NULL: yes, otherwise what is missing. Only while nothing runs
void facesTick(float sit, int at);     // once for every picture, before it is drawn: runs the machine. sit: 1, at: which game
void facesAway(void);                  // saves, switches off and gives back all memory
bool facesPlays(void), facesDrawn(void); // it runs; it has a picture to show
void facesPrepare(float slider); void facesEye(int i, float eye); void facesSent(void); // its picture, for each eye; the picture has been sent
void facesPad(unsigned held, unsigned down, int cx, int cy); unsigned facesHeld(void); // cx, cy: the Circle Pad
enum { FB_AGAIN = 1, FB_OVER, FB_SKIP, FB_PAUSE, FB_OLD, FB_THING = 32 }; // facesPress: the machine off and on, straight to the menu of the game, whether the startup is shown at all, a pause, the original's controls; FB_THING+n: takes thing n in hand
void facesPress(unsigned what); bool facesSkips(void), facesPaused(void), facesOldWay(void), facesHurry(void), facesStarts(void), facesMap(void), facesSilent(void); // hurry: runs ahead to the game; silent: the sound chip has no program
enum { FAC_THINGS = 13 }; int facesHand(void), facesHas(int k); const char* facesThingName(int k); int facesDisc(void); const char* facesFile(void); // what Link or Zelda has in hand (-1: nobody plays, 99: nothing); how many of thing k; which game; its packed file
enum { FAC_OFF, FAC_READING, FAC_READ, FAC_ON, FAC_BROKEN }; int facesState(void); int facesDone(void);
extern const char* facesWhy; const char* facesSays(void); // why it does not run; lines for the log
