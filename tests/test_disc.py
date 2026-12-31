"""Validate Mode 2/Form 1 CD data independently of the emulator's permissive boot parser."""
from pathlib import Path
import sys,re,struct
binfile,exe=map(Path,sys.argv[1:3])
raw=binfile.read_bytes()
assert len(raw)%2352==0
def sector(i):
    p=raw[i*2352:(i+1)*2352]
    assert len(p)==2352 and p[:12]==b'\x00'+b'\xff'*10+b'\x00' and p[15]==2
    assert not (p[18]&0x20), 'Mode 2 Form 1 required'
    return p[24:2072]
def filedata(extent,size):return b''.join(sector(extent+i) for i in range((size+2047)//2048))[:size]
def record(rec):
    n=rec[32]
    return (rec[33:33+n],int.from_bytes(rec[2:6],'little'),int.from_bytes(rec[10:14],'little'))
pvd=sector(16);assert pvd[:7]==b'\x01CD001\x01'
assert pvd[8:40].rstrip()==b'PLAYSTATION'
_,e,n=record(pvd[156:156+pvd[156]])
directory=filedata(e,n);files={};i=0
while i<len(directory):
    length=directory[i]
    if length==0:i=(i//2048+1)*2048;continue
    name,extent,size=record(directory[i:i+length]);i+=length
    files[name]=(extent,size)
cnf=filedata(*files[b'SYSTEM.CNF;1'])
boot=cnf.splitlines()[0]
m=re.fullmatch(rb'BOOT\s*=\s*cdrom:\\([A-Z0-9_]{1,8}\.[A-Z0-9_]{1,3};1)',boot)
assert m, f'Invalid strict BIOS boot path: {boot!r}'
image=filedata(*files[m.group(1)])
expected=exe.read_bytes()
assert image.startswith(b'PS-X EXE')
assert image==expected,'CD executable does not match native build'
print('Strict SYSTEM.CNF, ISO9660 directory, and byte-identical PS-X EXE verified')
