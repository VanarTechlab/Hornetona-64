# letreros.py : hace datos/letreros.bin, los carteles propios de la pista intermedia (los pone src/letreros.cpp)
# Cada uno: numero de textura, ancho, alto y paleta de 16 colores, y sus puntos a 4 bits. El color 0 no se usa (es el transparente).
import struct, math, sys, cairocffi as c
from PIL import Image, ImageEnhance, ImageDraw, ImageFilter, ImageChops
L=Image.LANCZOS
def cabe(im,w): return im.resize((w,round(im.height*w/im.width)),L)
def pega(f,im,x,y): f.paste(im,(round(x),round(y)),im)
# --- HORNETONA 64 (cartel, 128x64): el rotulo de rotulo.py
txt=open('rotulo.py').read(); ini=txt.index('NE='); a=txt.index('# nombre'); e=txt.index('s.flush(); im='); W,H,PAR=344,152,0.848; AN=W*PAR
s=c.ImageSurface(c.FORMAT_ARGB32,128*8,64*8); g=c.Context(s); g.scale(8,8); g.set_source_rgb(.97,.97,.97); g.paint(); g.save(); k=.415; g.translate(64-AN*k/2,1.5); g.scale(k,k); exec(txt[ini:e]); g.restore(); s.flush()
horn=Image.frombuffer('RGBA',(1024,512),bytes(s.get_data()),'raw','BGRa',s.get_stride(),1).convert('RGB').resize((128,64),L)
# --- BELIAL 64 (tela doble, 160x168)
b=Image.open('letreros/belial64.png').convert('RGBA'); f=Image.new('RGBA',(640,672)); d=ImageDraw.Draw(f)
for y in range(672): t=max(0,1-abs(y-400)/330); d.line((0,y,640,y),fill=(int(18+95*t),int(4+8*t),4,255))
def difumina(im,m,arriba=True):  # las llamas se apagan hacia los bordes del recorte
    a=Image.new('L',im.size); ImageDraw.Draw(a).rectangle((m,m*2 if arriba else m,im.width-m,im.height-m),fill=255); a=a.filter(ImageFilter.GaussianBlur(m*.6)); r=im.copy(); r.putalpha(ImageChops.multiply(im.getchannel('A'),a)); return r
u=cabe(b.crop((0,60,870,493)),640); v=cabe(b.crop((860,60,1200,440)),470); pega(f,difumina(v,30),85,170); pega(f,difumina(u,16),0,20)
bel=ImageEnhance.Contrast(ImageEnhance.Brightness(f.convert('RGB').resize((160,168),L)).enhance(1.25)).enhance(1.2)
# --- GOLDEN BALLOON 3DS (tela sola, 80x167)
o=Image.open('letreros/golden_balloon.png').convert('RGB'); i=Image.open('letreros/golden_balloon_icono.png').convert('RGBA'); f=Image.new('RGB',(320,668),(10,70,215)); d=ImageDraw.Draw(f)
for y in range(668): d.line((0,y,320,y),fill=(int(8+60*y/668),int(60+110*y/668),int(205+40*y/668)))
gl=i.crop((36,12,206,178)).resize((300,293),L); m=Image.new('L',gl.size); ImageDraw.Draw(m).ellipse((18,4,284,286),fill=255); f.paste(gl.convert('RGB'),(10,14),m)
def funde(im,m): a=Image.new('L',im.size); ImageDraw.Draw(a).rectangle((0,m,im.width,im.height-m),fill=255); return a.filter(ImageFilter.GaussianBlur(m*.5))
t=o.crop((46,28,226,97)).resize((320,176),L); f.paste(t,(0,322),funde(t,8))
t=o.crop((98,95,155,125)).resize((232,122),L); a=Image.new('L',t.size); ImageDraw.Draw(a).rounded_rectangle((8,8,222,112),26,fill=255); f.paste(t,(44,522),a)
gb=ImageEnhance.Color(f.resize((80,167),L)).enhance(1.1)
def indexa(im,nitidez=80):
    im=im.filter(ImageFilter.UnsharpMask(1,nitidez,0)); q=im.quantize(15,method=Image.MEDIANCUT,dither=0); q=im.quantize(15,kmeans=6,dither=0); p=(q.getpalette()+[0]*45)[:45]; return [v+1 for v in q.tobytes()],[0]+[0x8000|p[3*k]>>3|p[3*k+1]>>3<<5|p[3*k+2]>>3<<10 for k in range(15)]
out=b''; vista=Image.new('RGB',(128+160+80+20,170),(60,60,60)); X=0
for im,partes in ((horn,((1218,0,64),(1219,64,64))),(bel,((1135,0,80),(1136,80,80))),(gb,((1134,0,80),))):
    ix,pal=indexa(im); w,h=im.size
    for tn,x0,pw in partes: out+=struct.pack('>4H16H',tn,pw,h,0,*pal)+bytes(ix[y*w+x]<<4|ix[y*w+x+1] for y in range(h) for x in range(x0,x0+pw,2))
    r=Image.new('RGB',(w,h)); r.putdata([((pal[v]&31)<<3,(pal[v]>>5&31)<<3,(pal[v]>>10&31)<<3) for v in ix]); vista.paste(r,(X,0)); X+=w+10
open('../datos/letreros.bin','wb').write(out); print(len(out),'octetos')
if len(sys.argv)>1: vista.resize((vista.width*4,vista.height*4),0).save(sys.argv[1])
