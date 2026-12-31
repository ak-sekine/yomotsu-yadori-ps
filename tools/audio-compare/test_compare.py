"""Minimal libretro frontend for PCSX-ReARMed HLE, no proprietary BIOS.
Usage: python tests/emulator_smoke.py /path/to/pcsx_rearmed_libretro.so build/yomotsu-yadori-ps.cue output-dir
Captures actual emulated framebuffer and feeds the PS1 controller.
"""
import ctypes as C, sys, os, hashlib, subprocess, struct
from pathlib import Path
from PIL import Image
core=C.CDLL(sys.argv[1])
rom=Path(sys.argv[2]).resolve()
out=Path(sys.argv[3]).resolve();out.mkdir(parents=True,exist_ok=True)
base=out/'hle';base.mkdir(exist_ok=True);os.chdir(base)
SYSTEM=str(base).encode()
class Info(C.Structure):
 _fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
class Var(C.Structure):
 _fields_=[('key',C.c_char_p),('value',C.c_char_p)]
envtype=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p)
vidtype=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
audtype=C.CFUNCTYPE(None,C.c_int16,C.c_int16)
batchtype=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t)
polltype=C.CFUNCTYPE(None)
inputtype=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
pixel=0; last=None; buttons=set(); audio_peak=0; vals={b'pcsx_rearmed_bios':b'HLE',b'pcsx_rearmed_region':b'ntsc',b'pcsx_rearmed_frameskip':b'disabled'}
@envtype
def env(cmd,p):
 global pixel
 if cmd in (9,30,31): C.cast(p,C.POINTER(C.c_char_p))[0]=SYSTEM;return True
 if cmd==10: pixel=C.cast(p,C.POINTER(C.c_int))[0];return True
 if cmd==15:
  v=C.cast(p,C.POINTER(Var)).contents;val=vals.get(v.key)
  if val:v.value=val;return True
  return False
 if cmd==17:C.cast(p,C.POINTER(C.c_bool))[0]=False;return True
 if cmd==51:C.cast(p,C.POINTER(C.c_bool))[0]=False;return True
 return cmd in (3,8,11,16,18,32,37,39,65,67)
@vidtype
def video(ptr,w,h,pitch):
 global last
 if ptr and ptr not in (C.c_void_p(-1).value,0):
  last=(C.string_at(ptr,pitch*h),w,h,pitch,pixel)
@audtype
def audio(l,r):
 global audio_peak
 audio_peak=max(audio_peak,abs(l),abs(r))
@batchtype
def batch(p,n):
 global audio_peak
 if p and n:
  b=C.cast(p,C.POINTER(C.c_int16))
  audio_peak=max(audio_peak,max(abs(b[i]) for i in range(n*2)))
 return n
@polltype
def poll():pass
@inputtype
def inp(port,dev,index,key):
 if port==0 and dev==5:return axes.get((index,key),0)
 return int(port==0 and dev==1 and key in buttons)
axes={}
for name,cb in [('environment',env),('video_refresh',video),('audio_sample',audio),('audio_sample_batch',batch),('input_poll',poll),('input_state',inp)]:
 getattr(core,'retro_set_'+name)(cb)
core.retro_init()
core.retro_load_game.argtypes=[C.POINTER(Info)];core.retro_load_game.restype=C.c_bool
assert core.retro_load_game(C.byref(Info(os.fsencode(rom),None,0,None))),"couldn't load disc"
core.retro_set_controller_port_device(0,517 if "--analog" in sys.argv[4:] else 1)
def run(n):
 for _ in range(n):core.retro_run()
def tap(key,n=4):buttons.add(key);run(n);buttons.clear();run(6)
def shot(name):
 assert last is not None,"no video frame"
 buf,w,h,pitch,fmt=last; raw=b''.join(buf[y*pitch:y*pitch+w*(4 if fmt==1 else 2)] for y in range(h))
 if fmt==1: im=Image.frombytes('RGB',(w,h),raw,'raw','BGRX')
 elif fmt==2: im=Image.frombytes('RGB',(w,h),raw,'raw','BGR;16')
 else: im=Image.frombytes('RGB',(w,h),raw,'raw','BGR;15')
 im.save(out/(name+'.png'));print(name,(w,h),len(set(im.getdata())),hashlib.sha256(raw).hexdigest()[:12],flush=True)
 return im.tobytes()
run(270);print("playback peak",audio_peak,flush=True);assert audio_peak>0
run(260);shot('compare')
elf=rom.parent/'probe.elf'
syms=subprocess.check_output(['nm','-S',str(elf)],text=True)
core.retro_get_memory_data.argtypes=[C.c_uint];core.retro_get_memory_data.restype=C.c_void_p
ram=core.retro_get_memory_data(2)
for name,expected in [('sample',4416),('manual',64),('dma',64)]:
 a=int(next(l.split()[0] for l in syms.splitlines() if l.endswith(' b '+name)),16)&0x1fffff
 data=struct.unpack('<12i',C.string_at(ram+a,48))
 print(name,data,flush=True)
 assert data[0]==data[1]==1 and data[6]==expected, data
core.retro_unload_game();core.retro_deinit()
