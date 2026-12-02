/* Monkey Island 2 screensaver for LOC SHELL. The runtime is the DOS Scenes
   VGA scene (src/vgascene.c, MIT), compiled with its ds* names renamed to mv*
   so it links beside the Island runtime. The art and music are not shipped:
   C:\LOCSHELL\MI2 holds a pack extracted from the owner's own copy. */
#ifndef MI2_SAV_H
#define MI2_SAV_H
#ifdef __cplusplus
extern "C" {
#endif
int mvBegin(const char *directory);
void mvStep(void);
void mvEnd(void);
int mvKey(unsigned key);
unsigned mvGetVolume(void);
void mvUnload(void);
extern unsigned long mvFrames,mvSceneTicks;
extern unsigned mvError,mvAdlib,mvFault,mvHighParagraphs,mvLowParagraphs;
#ifdef __cplusplus
}
#endif
#endif
