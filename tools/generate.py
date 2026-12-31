from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import stages as s, puzzles as p
from japanese import localize
import math,json,re,sys,collections
ROOT=Path(__file__).resolve().parents[1]
def q(x): return json.dumps(localize(x),ensure_ascii=False)
def msg(key): return '\n'.join(p.CLUES.get(key,s.TEXT.get(key,())))
acts=sorted({a for ts in p.ROOM_TARGETS.values() for _,a,_ in ts} | {'Door'})
enums={a:i for i,a in enumerate(acts)}
codes=['#pragma once','enum {']+[f' ACT_{a}={i},' for a,i in enums.items()]+['};']
(ROOT/'src/actions.h').write_text('\n'.join(codes)+'\n')
d=s.DIRECTIONS
names=s.floor_map_names()
world=s.WORLD_CELLS
worldat={pos:i for i,pos in enumerate(world)}
walls={'fusuma':2,'wooddoor':3,'lock-slider':4}
room_ids={cell:i for i,cell in enumerate(sorted(p.ROOM_TARGETS))}
lines=['/* Generated from pinned GB map and puzzle definitions. */','#include "data.h"','#include "actions.h"','const Cell cells[CELL_COUNT]={']
for i,(x,z) in enumerate(world):
    reg=s.REGIONS[i]
    nxt=[]; portal=[]; wall=[]; need=[]
    for h,(dx,dz) in enumerate(d):
        local=(h-s.REGION_TURNS[reg])%4
        po=s.PORTALS.get((i,local))
        n=worldat.get((x+dx,z+dz),-1)
        if po:
            n=-1; pto,ph,mask=po; typ=5; portal.append(pto);need.append(mask)
        else:
            portal.append(-1);need.append(0)
            typ=1
            if n>=0 and s.REGIONS[n]==reg:
                pair=frozenset((s.CELLS[i],s.CELLS[n]))
                kind=s.DOORS.get(pair)
                if kind: typ=walls[kind]
                elif i not in s.ROOM_SPECS and n not in s.ROOM_SPECS: typ=0
                else: n=-1
            else: n=-1
            if typ==1 and (s.CELLS[i],local) in s.SHOJI_EDGES: typ=6
        nxt.append(n);wall.append(typ)
    closet=(s.CLOSETS[i]+s.REGION_TURNS[reg])%4 if i in s.CLOSETS else 255
    lock=1 if i in (*s.LOCKED_REFUGES,*s.ADDITIONAL_LOCKED_REFUGES) else 0
    guest=int(i in s.RESIDENTS or i==81)
    arr=lambda v:'{'+','.join(map(str,v))+'}'
    lines.append(f' {{{x},{z},{arr(nxt)},{arr(portal)},{arr(wall)},{arr(need)},{reg},{int(i in s.ROOM_SPECS)},{closet},{lock},{guest},{room_ids.get(i,-1)*4 if i in room_ids else -1},{q(names[i])}}},')
lines+=['};','const Target targets[ROOM_COUNT*4]={']
for cell in sorted(p.ROOM_TARGETS):
    for label,act,art in p.ROOM_TARGETS[cell]:
        key=s.RESIDENTS[cell][0] if act=='InspectResident' else act
        lines.append(f' {{{q(label)},ACT_{act},{q(art)},{q(msg(key))}}},')
lines+=['};','const char *tool_labels[22]={'+','.join(map(q,p.TOOL_LABELS))+'};','const char *intro[6]={'+','.join(q(msg(k)) for k in ('IntroWake','IntroHost','IntroThreat','IntroReturn','IntroCrystal','IntroMap'))+'};','const char *host_text[4]={'+','.join(q(msg('Host'+str(i))) for i in range(1,5))+'};','const int16_t spawn[5]={'+','.join(map(str,s.SPAWNS))+'};','const int16_t turn_sin[256]={'+','.join(str(round(math.sin(math.tau*i/256)*4096)) for i in range(256))+'};']
# All strings use generated 16px kana/kanji glyphs. Include UI strings in C.
jpn=''.join(lines)+(ROOT/'src/game.c').read_text()+(ROOT/'src/main.c').read_text()+(ROOT/'src/render.c').read_text()
chars=sorted({c for c in jpn if ord(c)>=32 and (ord(c)<127 or ord(c)>127)}-{'\n','\r','\t'})
# Limit to actual UI glyphs (all Japanese + printable ASCII).
assert len(chars)<=2560, 'font atlas capacity exceeded'
font=ImageFont.truetype(str(Path(sys.argv[1]) if len(sys.argv)>1 else '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc'),14,index=0)
lines+=['const uint16_t font_chars[]={'+','.join(str(ord(c)) for c in chars)+'};','const int font_count=sizeof(font_chars)/sizeof(font_chars[0]);','const uint8_t font_bitmap[][32]={']
for c in chars:
    im=Image.new('L',(16,16),0); draw=ImageDraw.Draw(im)
    b=draw.textbbox((0,0),c,font=font); w,h=b[2]-b[0],b[3]-b[1]
    draw.text(((16-w)//2-b[0],(16-h)//2-b[1]),c,font=font,fill=255)
    pix=list(im.getdata()); bs=[sum((1<<(7-k)) if pix[i+k]>=96 else 0 for k in range(8)) for i in range(0,256,8)]
    lines.append(' {'+','.join(str(n) for n in bs)+'},')
lines+=['};']
# Texture bank: 4-bit indexed, 64x64, each CLUT independent.
materials=['plaster','wood','floor','tatami','fusuma','wooddoor','closet','shoji','ceiling','ghost','host','guest','shelf','desk','jar','lantern']
palettes=[]
for i,name in enumerate(materials):
    im=Image.open(ROOT/'assets'/(name+'.png')).convert('RGB').resize((64,64),Image.Resampling.BOX)
    im=im.quantize(16,method=Image.Quantize.MEDIANCUT)
    pal=im.getpalette()[:48]; palettes.append([max(1,(pal[k]>>3)|((pal[k+1]>>3)<<5)|((pal[k+2]>>3)<<10)) for k in range(0,48,3)])
    pix=list(im.getdata()); vals=[pix[j]|pix[j+1]<<4 for j in range(0,len(pix),2)]
    lines.append('static const uint8_t tex'+str(i)+'[2048]={'+','.join(str(n) for n in vals)+'};')
lines+=['const uint8_t *material_texels[]={'+','.join('tex'+str(i) for i in range(len(materials)))+'};','const uint16_t material_palettes[][16]={'+','.join('{'+','.join(map(str,pa))+'}' for pa in palettes)+'};']
(ROOT/'src/data.c').write_text('\n'.join(lines)+'\n')
print('generated',len(world),'cells',len(room_ids),'rooms',len(chars),'glyphs',len(materials),'textures')
