/* Exercise the actual server saver lifecycle with the DOS Scenes VGA runtime
   (the Monkey Island 2 option), beside the Island runtime it is linked with. */
#define DA_GRAPHICS_SAVER
#define DA_ISLAND_SAVER
#define DA_MI2_SAVER
#define DA_SAVER_CONFIG "C:\\SAVER.CFG"
#include "../management/DASHBOARD.H"
#include <assert.h>
#include <direct.h>
#include <malloc.h>
static unsigned short original[2000];
static unsigned char font[8192];
static void (__interrupt __far *irq0)(void);
static unsigned largest(void){unsigned n=0;_dos_allocmem(0xffff,&n);return n;}
static void restored(void) {
 unsigned i; union REGS r;
 assert(!daSleeping && !daMi2 && !daIsland && !daGraphics);
 assert(_dos_getvect(8)==irq0);
 assert(*((unsigned char far *)MK_FP(0x40,0x49))==3);
 for(i=0;i<2000;i++)assert(daVideo[i]==original[i]);
 daFontCopy(0);assert(!memcmp(font,daFont,8192));
 outp(0x3c7,2);assert(inp(0x3c9)==12);assert(inp(0x3c9)==23);assert(inp(0x3c9)==34);
 r.h.ah=3;r.h.bh=0;int86(0x10,&r,&r);assert(r.x.cx==0x040a && r.x.dx==0x0c22);
}
static void enter(void) {
 daSaver=DA_SAVER_MI2;daTimeout=1;daTimeoutTicks=18;daIdle=daNow()-40;
 daPoll(0);assert(daSleeping && daMi2 && !mvError);
}
/* The shown page (unchained, linear order) and the DAC, as SCENEVGA /DUMP writes them. */
static void dump(void) {
 FILE *f=fopen("MI2.RAW","wb");unsigned y,p,i;static unsigned char row[320];
 volatile unsigned char far *v;
 assert(f);
 for(y=0;y<200;y++){
  v=MK_FP(0xa000,8192U+y*80U);
  for(p=0;p<4;p++){outp(0x3ce,4);outp(0x3cf,p);for(i=0;i<80;i++)row[i*4+p]=v[i];}
  assert(fwrite(row,1,320,f)==320);
 }
 outp(0x3c7,0);for(i=0;i<768;i++)fputc(inp(0x3c9),f);
 fclose(f);f=fopen("MI2FRAME.TXT","w");fprintf(f,"%lu\n",mvSceneTicks);fclose(f);
}
int main(void) {
 unsigned i,round,free_before;unsigned long start;union REGS r;FILE *f;
 char before[128],after[128];
 void far *reserve[3];
 freopen("MI2TEST.LOG","w",stderr);setvbuf(stderr,NULL,_IONBF,0);
 r.x.ax=3;int86(0x10,&r,&r);remove(DA_SAVER_CONFIG);daInit();
 assert(DA_SAVER_COUNT==6 && !strcmp(daSaverKeys[DA_SAVER_MI2],"mi2") && DA_SAVER_OFF==5);
 for(i=1;i<=DA_SAVER_COUNT;i++){assert(daSelectSaver());assert(daSaver==i%DA_SAVER_COUNT);daInit();assert(daSaver==i%DA_SAVER_COUNT);}
 daSaver=DA_SAVER_OFF;daPreview();daPoll(0);assert(!daSleeping);
 daDraw("READY","--","MI2 saver lifecycle",0,0,"TEST");
 r.h.ah=1;r.x.cx=0x040a;int86(0x10,&r,&r);r.h.ah=2;r.h.bh=0;r.x.dx=0x0c22;int86(0x10,&r,&r);
 daFontCopy(0);daFont[65*32]^=0x7e;daFontCopy(1);memcpy(font,daFont,8192);
 outp(0x3c8,2);outp(0x3c9,12);outp(0x3c9,23);outp(0x3c9,34);
 for(i=0;i<2000;i++)original[i]=daVideo[i];
 irq0=_dos_getvect(8);assert(getcwd(before,sizeof(before)));
 /* Leave less memory than an otherwise empty DOS test: approximate server footprint. */
 reserve[0]=_fmalloc(60000U);reserve[1]=_fmalloc(60000U);reserve[2]=_fmalloc(40000U);
 assert(reserve[0] && reserve[1] && reserve[2]);
 free_before=largest();
 for(round=0;round<4;round++) {
  enter();start=daNow();
  /* Past the half-second fade, so the DAC is the full palette with cycles applied. */
  while(mvSceneTicks<900)daPoll(0);
  fprintf(stderr,"scene adlib %u fault %u elapsed %lu high %u low %u error %u\n",(unsigned)mvAdlib,(unsigned)mvFault,daNow()-start,daMi2High,daMi2Low,(unsigned)mvError);
  assert(mvAdlib && !mvFault && daNow()-start>10 && daMi2Low+daMi2High>0);
  assert(daHandleKey('-') && daMi2);assert(daHandleKey('+') && daMi2);
  assert(daHandleKey('m') && daMi2);assert(daHandleKey('m') && daMi2);
  assert(daHandleKey('n') && daMi2);
  if(round==0)dump();
  fprintf(stderr,"round %u frames %lu ticks %lu high %u low %u\n",round,mvFrames,mvSceneTicks,daMi2High,daMi2Low);
  if(round&1)assert(daHandleKey(27));else daPoll(1);
  fprintf(stderr,"woke %u\n",round);restored();assert(getcwd(after,sizeof(after)) && !strcmp(before,after));
  /* Wake must hand every music block back to DOS before a game can launch. */
  fprintf(stderr,"free %u before %u\n",largest(),free_before);assert(largest()==free_before);
 }
 for(i=0;i<3;i++)_ffree(reserve[i]);
 assert(!rename("C:\\LOCSHELL\\MI2\\SCENE.VGA","C:\\LOCSHELL\\MI2\\MISSING.VGA"));
 daSaver=DA_SAVER_MI2;daPreview();daPoll(0);assert(daSleeping && !daMi2 && mvError==1);
 /* The starfield fallback keeps its grey ramp. */
 outp(0x3c7,1);assert(inp(0x3c9)==3);assert(inp(0x3c9)==3);assert(inp(0x3c9)==3);
 for(i=0;i<40;i++)daPoll(0);
 daPoll(1);restored();
 assert(!rename("C:\\LOCSHELL\\MI2\\MISSING.VGA","C:\\LOCSHELL\\MI2\\SCENE.VGA"));
 daSaver=DA_SAVER_OFF;daPreviewChoice=DA_SAVER_MI2;daPreviewPending=1;daPoll(1);
 assert(!daSleeping && daPreviewPending && daSaver==DA_SAVER_OFF);
 daPoll(0);assert(daSleeping && daMi2 && daSaver==DA_SAVER_MI2);
 daPoll(1);assert(daSaver==DA_SAVER_OFF);restored();
 /* Island still works beside it. */
 daSaver=3;daPreview();daPoll(0);assert(daSleeping && daIsland && !daMi2);
 while(isFrames<4)daPoll(0);
 daPoll(1);restored();
 remove(DA_SAVER_CONFIG);f=fopen("MI2PASS.TXT","w");assert(f);fputs("PASS repeated entry, AdLib controls, FTP/key wake, music memory released, IRQ/font/DAC/text/cursor/cwd restoration, starfield fallback, preview and Island alongside\n",f);fclose(f);
 return 0;
}
