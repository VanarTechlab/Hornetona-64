# rotulo.py salida.h ejemplo.png : el rotulo "HORNETONA 64" (dibujo propio), 256 colores, para la pantalla de titulo
import sys, math, cairocffi as c
from PIL import Image, ImageFont
W,H,PAR,E=344,152,0.848,8                       # puntos de la imagen; ancho real de un punto; aumento
s=c.ImageSurface(c.FORMAT_ARGB32,round(W*PAR*E),H*E); g=c.Context(s); g.scale(E,E); AN=W*PAR
NE=(.05,.05,.07); AM=(1,.76,0); RO=(.86,.08,.08); BL=(1,1,1)
FT='/usr/share/fonts/opentype/inter/InterDisplay-BlackItalic.otf'
from fontTools.ttLib import TTFont
from fontTools.pens.basePen import BasePen
F=TTFont(FT); GS=F.getGlyphSet(); CM=F.getBestCmap(); U=F['head'].unitsPerEm; CAP=F['OS/2'].sCapHeight
class P(BasePen):
    def _moveTo(s,p): g.move_to(*p)
    def _lineTo(s,p): g.line_to(*p)
    def _curveToOne(s,a,b,d): g.curve_to(*a,*b,*d)
    def _closePath(s): g.close_path()
def ancho(t,k,tr): return sum(GS[CM[ord(ch)]].width+tr for ch in t)*k-tr*k
def texto(t,x,y,alto,ancho_final,tr=-40):       # y: linea base; alto: de las mayusculas
    ky=alto/CAP; kx=ancho_final/ancho(t,1,tr); g.save(); g.translate(x,y); g.scale(kx,-ky); g.new_path()
    for ch in t: gl=GS[CM[ord(ch)]]; gl.draw(P(GS)); g.translate(gl.width+tr,0)
    g.restore()
# nombre
def nombre():
    texto('HORNETONA',5,84,38,AN-14)
nombre(); g.set_source_rgb(*NE); g.fill()
# corte de velocidad en las letras
g.save(); nombre(); g.clip()
for y,h,col in ((70.5,2.6,AM),(75,1.6,AM),(78.4,.9,AM)): g.rectangle(0,y,AN,h); g.set_source_rgb(*col); g.fill()
g.restore()
# 64
def cifra(): texto('64',AN-112,145,50,104)
cifra(); g.set_line_join(c.LINE_JOIN_ROUND); g.set_line_width(7); g.set_source_rgb(*NE); g.stroke()
cifra(); g.set_source_rgb(*AM); g.fill()
g.save(); cifra(); g.clip(); g.rectangle(0,121,AN,40); g.set_source_rgb(1,.55,0); g.fill(); g.restore()
# avispon volando hacia la derecha
def elip(x,y,a,b,r=0):
    g.save(); g.translate(x,y); g.rotate(r); g.scale(a,b); g.new_path(); g.arc(0,0,1,0,2*math.pi); g.restore()
g.save(); g.translate(186,27); g.rotate(-.10); g.scale(1.08,1.08)
for i,(y,l) in enumerate(((-6,62),(0,92),(6,74))):          # estela, a cuadros la del medio
    if i==1:
        n=14
        for k in range(n):
            for f in range(2):
                g.rectangle(-28-l+k*l/n,y-2.6+f*2.6,l/n+.05,2.65); g.set_source_rgb(*(NE if (k+f)%2 else BL)); g.fill()
        g.rectangle(-28-l,y-2.6,l,5.2); g.set_source_rgb(*NE); g.set_line_width(.7); g.stroke()
    else: g.move_to(-28-l,y); g.line_to(-26,y-1); g.line_to(-26,y+1); g.close_path(); g.set_source_rgb(*RO); g.fill()
def cuerpo():
    g.new_path(); g.move_to(-34,3); g.curve_to(-24,-10,-8,-11,4,-4); g.curve_to(6,0,5,5,2,7); g.curve_to(-10,13,-24,10,-34,3); g.close_path()
cuerpo(); g.set_source_rgb(*AM); g.fill()
g.save(); cuerpo(); g.clip()
for x in (-27,-18,-9): g.move_to(x,-14); g.line_to(x+4.6,-14); g.line_to(x+1.6,14); g.line_to(x-3,14); g.close_path(); g.set_source_rgb(*NE); g.fill()
g.restore(); cuerpo(); g.set_source_rgb(*NE); g.set_line_width(1.6); g.stroke()
elip(10,0,9,8); g.set_source_rgb(*NE); g.fill()                 # torax
elip(24,1.5,7.5,7); g.set_source_rgb(*AM); g.fill_preserve(); g.set_source_rgb(*NE); g.set_line_width(1.6); g.stroke()
g.move_to(22,-3.5); g.line_to(31,-.5); g.line_to(25,2.5); g.close_path(); g.set_source_rgb(*RO); g.fill_preserve(); g.set_source_rgb(*NE); g.set_line_width(1); g.stroke()  # ojo
g.set_line_width(1.4); g.move_to(26,-5); g.curve_to(29,-11,33,-12,37,-10); g.stroke(); g.move_to(29,-3); g.curve_to(33,-7,37,-7,40,-5); g.stroke()
for r,a,b,x,y in ((.62,17,5.2,-2,-15),(.28,14,4.2,-7,-8)):      # alas
    elip(x,y,a,b,r); g.set_source_rgb(.80,.90,.98); g.fill_preserve(); g.set_source_rgb(*NE); g.set_line_width(1.3); g.stroke()
g.restore()
s.flush(); im=Image.frombuffer('RGBA',(s.get_width(),s.get_height()),bytes(s.get_data()),'raw','BGRa',s.get_stride(),1).convert('RGBA')
im=im.resize((W,H),Image.LANCZOS); f=Image.new('RGBA',(W,H),(248,248,248,255)); m=Image.alpha_composite(f,im).convert('RGB'); al=im.getchannel('A')
q=m.quantize(63,dither=0); pal=q.getpalette()[:63*3]; px=q.load(); a=al.load()
idx=bytes((px[x,y]+1 if a[x,y]>=20 else 0) for y in range(H) for x in range(W))
p5=[0]+[(pal[i*3]>>3)<<11|(pal[i*3+1]>>3)<<6|(pal[i*3+2]>>3)<<1|1 for i in range(len(pal)//3)]
def lum(i): r,gg,b=pal[i*3:i*3+3]; return (r*3+gg*6+b)/10
gr=[0]+[(lambda v:(v>>3)<<11|(v>>3)<<6|(v>>3)<<1|1)(int(200+48*(lum(i)/248)**1.6)) for i in range(len(pal)//3)]
open(sys.argv[1],'w').write("// Hecho por rotulo.py\n#pragma once\nnamespace rotulo {\nconstexpr int kW = %d, kH = %d, kN = %d;\nalignas(16) inline const unsigned short kColor[2][%d] = {{%s}, {%s}};\nalignas(16) inline const unsigned char kPx[] = {%s};\n}\n"%(W,H,len(p5),len(p5),','.join(map(str,p5)),','.join(map(str,gr)),','.join(map(str,idx))))
m.resize((round(W*PAR*3),H*3),Image.LANCZOS).save(sys.argv[2])
