# icono.py : con el dibujo de rotulo.py hace el icono (instalador/icono.ico, icono.png) y la cabecera de la ventana (instalador/cabecera.png)
import sys, math, cairocffi as c
from PIL import Image
txt=open('rotulo.py').read(); ini=txt.index('NE='); a=txt.index('# nombre'); b=txt.index('# 64\n'); d=txt.index('# avispon'); e=txt.index('s.flush(); im=')
DEF,NOMBRE,CIFRA,BICHO=txt[ini:a],txt[a:e],txt[b:d],txt[d:e]
W,H,PAR=344,152,0.848; AN=W*PAR
def lienzo(w,h):
    global s,g; s=c.ImageSurface(c.FORMAT_ARGB32,w,h); g=c.Context(s)
def imagen(): s.flush(); return Image.frombuffer('RGBA',(s.get_width(),s.get_height()),bytes(s.get_data()),'raw','BGRa',s.get_stride(),1).convert('RGBA')
lienzo(8,8); exec(DEF); BL2=(.973,.973,.973)
def cuadros(x,y,w,h,n,f):
    t=w/n
    for i in range(n+1):
        for j in range(f):
            g.rectangle(x+i*t,y+j*h/f,min(t,x+w-(x+i*t)),h/f); g.set_source_rgb(*(NE if (i+j)%2 else (1,1,1))); g.fill()
# cabecera de la ventana, al doble (se reduce segun la pantalla)
K=2; lienzo(640*K,170*K); g.scale(K,K); g.set_source_rgb(*BL2); g.paint(); cuadros(0,160,640,10,64,2)
g.save(); g.translate(174,3); g.scale(1.0,1.0); exec(NOMBRE); g.restore(); imagen().convert('RGB').save('../instalador/cabecera.png')
# icono: el avispon encima del 64
def icono(n):
    lienzo(n,n); g.scale(n/256,n/256); r=44; m=6
    g.new_path(); g.arc(256-m-r,m+r,r,-math.pi/2,0); g.arc(256-m-r,256-m-r,r,0,math.pi/2); g.arc(m+r,256-m-r,r,math.pi/2,math.pi); g.arc(m+r,m+r,r,math.pi,1.5*math.pi); g.close_path()
    p=g.copy_path(); g.set_source_rgb(*BL2); g.fill_preserve(); g.save(); g.clip()
    if n>=48: cuadros(0,224,256,32,16,2)
    k=2.02 if n>=48 else 2.12; g.save(); g.translate(126-229.5*k,(115 if n>=48 else 124)-95*k); g.scale(k,k); exec(CIFRA,globals()); g.restore()
    k=2.65; g.save(); g.translate(131-190*k,76-24*k); g.scale(k,k); exec(BICHO,globals()); g.restore()
    g.restore(); g.new_path(); g.append_path(p); g.set_source_rgb(*NE); g.set_line_width(9 if n>=48 else 14); g.stroke(); return imagen()
T=[256,128,64,48,32,24,16]; L=[icono(t) if t>=48 else icono(t*8).resize((t,t),Image.LANCZOS) for t in T]
L[0].save('../instalador/icono.png'); L[0].save('../instalador/icono.ico',sizes=[(t,t) for t in T],append_images=L[1:])
if len(sys.argv)>1:
    o=Image.new('RGB',(1300,620),(90,110,140)); x=10
    for i in L: o.paste(i,(x,10),i); x+=i.width+14
    for j,i in enumerate(L[4:]): q=i.resize((i.width*5,)*2,Image.NEAREST); o.paste(q,(700+j*170,10),q)
    o.paste(Image.open('../instalador/cabecera.png').resize((1280,340)),(10,275)); o.save(sys.argv[1])
