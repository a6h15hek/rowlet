"""Makes components/rowlet/fonts.h: three tiny letters sets for the display.
TINY is drawn by hand (3 x 5 dots), SMALL, MID and BIG come from the free font Nunito (SIL Open Font License 1.1)."""
import os
from PIL import Image, ImageDraw, ImageFont
HERE=os.path.dirname(os.path.abspath(__file__))
T = {' ':'   |   |   |   |   ','0':'XXX|X X|X X|X X|XXX','1':' X |XX | X | X |XXX','2':'XXX|  X|XXX|X  |XXX','3':'XXX|  X| XX|  X|XXX','4':'X X|X X|XXX|  X|  X','5':'XXX|X  |XXX|  X|XXX','6':'XXX|X  |XXX|X X|XXX','7':'XXX|  X|  X| X | X ','8':'XXX|X X|XXX|X X|XXX','9':'XXX|X X|XXX|  X|XXX',
'A':' X |X X|XXX|X X|X X','B':'XX |X X|XX |X X|XX ','C':' XX|X  |X  |X  | XX','D':'XX |X X|X X|X X|XX ','E':'XXX|X  |XX |X  |XXX','F':'XXX|X  |XX |X  |X  ','G':' XX|X  |X X|X X| XX','H':'X X|X X|XXX|X X|X X','I':'XXX| X | X | X |XXX','J':'  X|  X|  X|X X| X ','K':'X X|X X|XX |X X|X X','L':'X  |X  |X  |X  |XXX','M':'X   X|XX XX|X X X|X   X|X   X','N':'X  X|XX X|X XX|X  X|X  X','O':' X |X X|X X|X X| X ','P':'XX |X X|XX |X  |X  ','Q':' X |X X|X X|XX | XX','R':'XX |X X|XX |X X|X X','S':' XX|X  | X |  X|XX ','T':'XXX| X | X | X | X ','U':'X X|X X|X X|X X|XXX','V':'X X|X X|X X|X X| X ','W':'X   X|X   X|X X X|XX XX|X   X','X':'X X|X X| X |X X|X X','Y':'X X|X X| X | X | X ','Z':'XXX|  X| X |X  |XXX',
'.':' | | | |X','-':'  |  |XX|  |  ',':':' |X| |X| ','/':'  X|  X| X |X  |X  ','%':'X X|  X| X |X  |X X','+':'   | X |XXX| X |   ','!':'X|X|X| |X','?':'XX |  X| X |   | X ',"'":'X|X| | | ','=':'  |XX|  |XX|  ','*':'XX|XX|  |  |  ','(':' X|X |X |X | X',')':'X | X| X| X|X ',',':'  |  |  | X|X ','_':'   |   |   |   |XXX','#':'X X|XXX|X X|XXX|X X'}
def pack(rows): 
    b=[]
    for r in rows:
        for i in range(0,len(r),8): b.append(int(''.join('1' if c else '0' for c in r[i:i+8]).ljust(8,'0'),2))
    return b
out=['#pragma once','// Letters for the display. Made by make_fonts.py: TINY drawn by hand, SMALL, MID and BIG from Nunito Black (SIL Open Font License 1.1).','#include "canvas.h"','namespace rowlet {']
def emit(name,first,last,glyphs,height):
    bits=[]; g=[]
    for c in range(first,last+1):
        w,h,x,y,step,rows=glyphs(chr(c)); g.append((w,h,x,y,step,len(bits))); bits+=pack(rows)
    out.append(f'static const Glyph {name}_G[] = {{'+','.join('{%d,%d,%d,%d,%d,%d}'%t for t in g)+'};'); out.append(f'static const uint8_t {name}_B[] = {{'+','.join(map(str,bits))+'};'); out.append(f'static const PixelFont {name} = {{{name}_G, {name}_B, {first}, {last}, {height}}};'); print(name,len(bits),'bytes')
def tiny(c):
    r=T.get(c.upper()) or T['?']; r=[[ch=='X' for ch in l] for l in r.split('|')]; return len(r[0]),5,0,0,len(r[0])+1,r
emit('TINY',32,126,tiny,5)
def ttf(path,size,only=None):
    f=ImageFont.truetype(path,size); top=-f.getbbox('H',anchor='ls')[1]                     # the line is as high as a capital letter
    def g(c):
        if only and c not in only: return 0,0,0,0,0,[]
        im=Image.new('1',(size*2,size*2)); ImageDraw.Draw(im).text((4,size),c,font=f,fill=1,anchor='ls'); b=im.getbbox(); step=max(1,round(f.getlength(c)))
        if not b: return 0,0,0,0,step,[]
        px=im.load(); return b[2]-b[0],b[3]-b[1],b[0]-4,b[1]-size+top,step,[[bool(px[x,y]) for x in range(b[0],b[2])] for y in range(b[1],b[3])]
    return g,top
N=os.path.join(HERE,'nunito-latin-900-normal.ttf')                              # get it with:  npm pack @fontsource/nunito  (package/files, change woff2 to ttf), or take Nunito Black from Google Fonts
g,h=ttf(N,13); emit('SMALL',32,90,g,h); g,h=ttf(N,18); emit('MID',32,90,g,h); g,h=ttf(N,37,'0123456789+-'); emit('BIG',43,57,g,h)
out.append('}  // namespace rowlet'); open('components/rowlet/fonts.h','w').write('\n'.join(out)+'\n')
