"""Append a Red Book audio track with three original diagnostic sine beeps.
No third-party recordings or music. Input is the locally built data track.
"""
import math,struct,sys
from pathlib import Path
src,out=map(Path,sys.argv[1:3]);data=src.read_bytes()
assert len(data)%2352==0
n=len(data)//2352
def msf(s):return f'{s//4500:02}:{s//75%60:02}:{s%75:02}'
samples=bytearray()
for i in range(44100*4):
 t=i/44100
 off=t%1
 gain=min(1,off/.025,max(0,(.42-off)/.025)) if t<3 else 0
 v=round(9000*gain*math.sin(2*math.pi*440*t))
 samples+=struct.pack('<hh',v,v)
assert len(samples)%2352==0
out.write_bytes(data+bytes(150*2352)+samples)
out.with_suffix('.cue').write_text(f'FILE "{out.name}" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    INDEX 00 {msf(n)}\n    INDEX 01 {msf(n+150)}\n')
