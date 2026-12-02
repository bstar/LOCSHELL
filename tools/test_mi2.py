#!/usr/bin/env python3
"""Test the Monkey Island 2 saver option: the DOS Scenes VGA runtime in the real
dashboard lifecycle, checked pixel- and DAC-exact against the pack.

The pack defaults to the redistributable VGA demo scene (dos-scenes
tools/make_vga_demo.py). MI2_PACK=/path/to/MI2 tests an owner-extracted room
pack instead; that art is never committed. Run tools/build.py --locshell with
DOS_SCENES_SOURCE pointing at a dos-scenes tree that has src/vgascene.c first."""
from pathlib import Path
import os,subprocess,shutil,sys
R=Path(__file__).resolve().parents[1];B=Path(os.environ.get('DOS_BUILD_DIR',R/'build')).resolve()
SCENES=Path(os.environ.get('DOS_SCENES_SOURCE',R/'third_party/dos-scenes/src')).resolve().parent
if not (B/'mi2.o').is_file():raise SystemExit('Build with a dos-scenes tree that has src/vgascene.c (mi2.o missing)')
pack=Path(os.environ['MI2_PACK']) if os.environ.get('MI2_PACK') else B/'vgademo'
if not os.environ.get('MI2_PACK'):
 shutil.rmtree(pack,ignore_errors=True)
 subprocess.run([sys.executable,str(SCENES/'tools/make_vga_demo.py'),'--output',str(pack)],check=True,stdout=subprocess.DEVNULL)
shutil.rmtree(B/'LOCSHELL/ISLAND',ignore_errors=True)
subprocess.run([sys.executable,str(SCENES/'tools/pack_island.py'),'--output',str(B/'LOCSHELL/ISLAND')],check=True,stdout=subprocess.DEVNULL)
target=B/'LOCSHELL/MI2';shutil.rmtree(target,ignore_errors=True)
shutil.copytree(pack,target,ignore=shutil.ignore_patterns('VOLUME.CFG','VOLUME.BAK','VOLSET.TMP','LAST.VGA'))
subprocess.run(['wcl','-q','-bt=dos','-0','-ml','-i='+str(B),'-i='+str(R/'management'),'-fe='+str(B/'MI2TEST.EXE'),str(R/'tools/mi2_test.c'),str(B/'mi2.o'),str(B/'island.o'),str(B/'mathsave.o'),str(B/'heapwalk.o')],cwd=B,check=True)
(B/'MI2PASS.TXT').unlink(missing_ok=True)
cfg=B/'mi2-test.conf';cfg.write_text(f'[sdl]\noutput=surface\n[dosbox]\nmachine=svga_s3\nquit warning=false\n[cpu]\ncore=normal\ncputype=386\nfpu=false\ncycles=fixed 8000\n[sblaster]\nsbtype=none\noplmode=opl2\n[autoexec]\nmount c {B}\nc:\nMI2TEST.EXE\nexit\n')
subprocess.run([os.environ.get('DOSBOX','dosbox-x'),'-fastlaunch','-silent','-nomenu','-nogui','-conf',str(cfg)],env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy'),stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=240,check=True)
assert (B/'MI2PASS.TXT').exists(),(B/'MI2TEST.LOG').read_text()
sys.path.insert(0,str(SCENES/'tests'));import vgaref
pix,pal,cycles=vgaref.load(target/'SCENE.VGA');t=int((B/'MI2FRAME.TXT').read_text())
raw=(B/'MI2.RAW').read_bytes();assert len(raw)==64768
bad=sum(x!=y for x,y in zip(raw[:64000],pix));assert bad==0,('pixels',bad)
bad=sum(x!=y for x,y in zip(raw[64000:],vgaref.dac(pal,cycles,t)));assert bad==0,('dac',bad,t)
print((B/'MI2PASS.TXT').read_text().strip());print(f'PASS all 64000 pixels and 768 DAC bytes at scene tick {t}, 386 without FPU, {pack.name} pack')
