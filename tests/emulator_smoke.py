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
# Read-only inspection of the native game's RAM for the test, never mutate it.
elf=rom.parent/'yomotsu.elf'
syms=subprocess.check_output(['nm','-S',str(elf)],text=True)
addr=int(next(l.split()[0] for l in syms.splitlines() if l.endswith(' b game')),16)&0x1fffff
core.retro_get_memory_data.argtypes=[C.c_uint];core.retro_get_memory_data.restype=C.c_void_p
def state():
 ram=core.retro_get_memory_data(2)
 return struct.unpack('<16i',C.string_at(ram+addr+376,64))
def measure(label, rotate=False):
 start=state()[15]; gaps=[]; last=start; span=0
 if rotate: buttons.add(7)
 for _ in range(240):
  run(1); now=state()[15]; span+=1
  if now!=last:
   if last!=start:gaps.append(span)
   last=now;span=0
 if rotate: buttons.clear();run(6)
 print("PERF",label,"updates",last-start,"over 240 VBlanks","max gap",max(gaps,default=0),flush=True)
def turn_to(angle):
 for _ in range(120):
  cur=state()[3];diff=(angle-cur+128)%256-128
  if abs(diff)<=2:break
  buttons.add(7 if diff>0 else 6);run(2);buttons.clear()
 else:raise AssertionError('turn failed')
 run(6)
def walk_until(check,limit=220):
 buttons.add(4)
 for _ in range(limit):
  run(2)
  if check(state()):break
 else:raise AssertionError(('walk failed',state()))
 buttons.clear();run(4)
run(220);assert state()[6]==0, state();title=shot('title')
tap(0);run(20);assert state()[6]==1;wake=shot('opening');assert title!=wake
for i in range(6):tap(0)
run(20);assert state()[6]==2 and state()[2]==80;room=shot('starting_room');assert room!=wake
# Save via the actual diary menu and inspect the emulated memory card.
# Starting room desk is in front, slightly below eye height.
buttons.add(13);run(10);buttons.clear();run(8)
shot('desk_focus')
tap(0);assert state()[6]==8,state()
tap(0);run(30);save=shot('diary');print('diary state',state()[6],flush=True)
tap(8);run(6);assert state()[6]==2
buttons.add(12);run(10);buttons.clear();run(8)
turn_to(192);turned=shot('turn');assert room!=turned,"turn did not produce a new view"
tap(2);run(10);assert state()[6]==9;mapview=shot('map');assert mapview!=turned
tap(8);run(6);assert state()[6]==2
turn_to(0);walk_until(lambda s:s[1]<1300);tap(0);assert state()[6]==2
walk_until(lambda s:s[2]==85 and abs(s[1])<=65);shot('hub_corridor')
# Optional visual regression sweep at the old-wing entrance, where oblique
# fusuma handles were stretched and black wedges appeared along the screen edge.
if '--rotation' in sys.argv[4:]:
 for angle in (0,16,32,48,64,96,128,160,192,224,240):
  turn_to(angle);shot('old_wing_angle_'+str(angle))

turn_to(64);walk_until(lambda s:s[2]==83 and abs(s[0])<=65)
turn_to(0);walk_until(lambda s:s[2]==82 and s[1]<-1900);tap(0);run(12)
assert state()[2]==318, state();shot('guest_wing')
if '--performance' in sys.argv[4:]:
 measure('guest_wing');measure('guest_rotation',True)
 core.retro_reset();run(220);tap(0);run(20)
 for i in range(6):tap(0)
 run(20);assert state()[6]==2 and state()[2]==80
 measure('starting_room');measure('starting_room_rotation',True)
 core.retro_unload_game();core.retro_deinit();sys.exit(0)
tap(2,12);run(12);shot('guest_map');assert state()[6]==9
# Optional live HUD regression: walk toward the actual patrol, then check
# that a light-coloured marker appears in the native circular crystal.
if '--hud' in sys.argv[4:]:
 tap(8,12);run(12);assert state()[6]==2
 route=[(0,27,0,-12288),(3,28,-1536,-12288),(3,29,-3072,-12288),(3,30,-4608,-12288),(0,32,-4608,-13824),(0,34,-4608,-15360),(0,36,-4608,-16896),(0,41,-4608,-18432),(0,106,-4608,-19968),(0,107,-4608,-21504),(0,113,-4608,-23040),(0,115,-4608,-24576),(0,117,-4608,-26112),(0,119,-4608,-27648)]
 for d,c,tx,tz in route:
  turn_to(d*64)
  walk_until(lambda st:st[2]==c and (abs(st[0]-tx)<500 and abs(st[1]-tz)<250 if d%2==0 else abs(st[0]-tx)<250 and abs(st[1]-tz)<500),120)
 for i in range(125):
  run(1);buf,w,h,pitch,fmt=last
  raw=b''.join(buf[y*pitch:y*pitch+w*(4 if fmt==1 else 2)] for y in range(h))
  im=Image.frombytes('RGB',(w,h),raw,'raw','BGRX' if fmt==1 else 'BGR;16' if fmt==2 else 'BGR;15')
  crop=im.crop((266,105,317,156))
  bright=sum(1 for r,g,b in crop.getdata() if g>220 and b>200 and 100<r<170)
  if bright>8:
   shot('crystal_live_ghost');print('crystal dot pixels',bright,flush=True);break
 else:raise AssertionError('no live ghost crystal mark')
print('native movement, actual room doorway, hub portal, map and audio peak',audio_peak,flush=True)
assert audio_peak>0
core.retro_get_memory_size.argtypes=[C.c_uint];core.retro_get_memory_size.restype=C.c_size_t
size=core.retro_get_memory_size(0)
mem=core.retro_get_memory_data(0)
print('memory-card bytes',size, 'save filename found',bool(mem and b'YOMOTSU_PS_001' in C.string_at(mem,size)),flush=True)
core.retro_reset(); run(220); shot('title_after_reset')
saved=struct.unpack('<i',C.string_at(core.retro_get_memory_data(2)+addr+48,4))[0]
print('saved flag after emulated reset',saved,flush=True)
assert saved==1,'memory card diary survives an emulated reset'
tap(5);tap(0);run(12);assert state()[6]==2 and state()[2]==80,'Continue returns to the saved room'
# Cross starts/decides; Circle cancels menus and sprints in exploration.
tap(1,12);assert state()[6]==5,state()
tap(8,12);assert state()[6]==2,state()
turn_to(0)
def doorway_open():return bool(C.string_at(core.retro_get_memory_data(2)+addr+52+80,1)[0]&1)
assert not doorway_open()
tap(0,12);assert doorway_open();shot("door_open")
tap(0,12);assert not doorway_open();shot("door_closed")
before=state()
def movement_tick(keys):
 old=state()[15];buttons.update(keys)
 for _ in range(20):
  run(1)
  if state()[15]!=old:break
 else:raise AssertionError('movement tick did not advance')
 buttons.clear()
 return state()
walk=movement_tick((4,))
dash=movement_tick((4,8))
assert before[4]==walk[4]==1000, (before,walk)
assert walk[1]-dash[1]>before[1]-walk[1]>0, (before,walk,dash)
assert dash[4]<walk[4], (walk,dash)
print('Cross decision, Circle cancel/sprint; native walk/dash distances and stamina',before[1]-walk[1],walk[1]-dash[1],dash[4],flush=True)
if "--analog" in sys.argv[4:]:
 before=state();axes[(1,0)]=20000;run(12);axes.clear();run(10);after=state()
 assert after[3]!=before[3],(before,after)
 before_image=shot("analog_view");axes[(1,1)]=20000;run(12);axes.clear();run(10)
 assert shot("analog_look_down")!=before_image
 before=state();axes[(0,0)]=16000;run(12);axes.clear();run(10);after=state()
 assert after[:2]!=before[:2] and after[3]==before[3],(before,after)
 print("DualShock analog right yaw/pitch and left strafe verified",flush=True)



core.retro_unload_game();core.retro_deinit()
