# mando.py : hace datos/mando.bin, el esquema del mando de N64 de la pantalla Key Configuration (lo pone src/game/code_0601a.cpp)
# Dibujo propio, 352x224 en figuras de 8x8 con cuatro paletas de 16 colores.
import struct, sys, math, numpy as np, cairocffi as c
from PIL import Image
W,H,E=352,224,6; FONDO=(0,0,40)
s=c.ImageSurface(c.FORMAT_ARGB32,W*E,H*E); g=c.Context(s); g.scale(E,E)
def rgb(v): g.set_source_rgb(*[k/255 for k in v])
def caja(x,y,w,h,r):
    g.new_path()
    for a,b,q in ((x+w-r,y+r,-.5),(x+w-r,y+h-r,0),(x+r,y+h-r,.5),(x+r,y+r,1)): g.arc(a,b,r,q*math.pi,(q+.5)*math.pi)
    g.close_path()
def pinta(col,borde=(10,10,16),an=1.6): rgb(col); g.fill_preserve(); rgb(borde); g.set_line_width(an); g.stroke()
def letra(t,x,y,tam,col=(255,255,255)):
    g.select_font_face('DejaVu Sans',c.FONT_SLANT_NORMAL,c.FONT_WEIGHT_BOLD); g.set_font_size(tam); e=g.text_extents(t); g.move_to(x-e[0]-e[2]/2,y-e[1]-e[3]/2); rgb(col); g.show_text(t)
def boton(x,y,r,col,luz):
    g.new_path(); g.arc(x,y,r,0,7); pinta(col); g.new_path(); g.arc(x,y,r-2,math.pi*1.05,math.pi*1.6); rgb(luz); g.set_line_width(1.2); g.stroke()
rgb(FONDO); g.paint()
def grad(x0,y0,x1,y1,*cs):
    p=c.LinearGradient(x0,y0,x1,y1)
    for k,v in enumerate(cs): p.add_color_stop_rgb(k/(len(cs)-1),*[q/255 for q in v])
    g.set_source(p)
def bola(x,y,r,col,osc,luz):  # boton con volumen
    g.new_path(); g.arc(x,y,r+1.1,0,7); rgb((6,6,8)); g.fill(); p=c.RadialGradient(x-r*.35,y-r*.45,r*.1,x,y,r*1.05)
    for k,v in ((0,luz),(.45,col),(1,osc)): p.add_color_stop_rgb(k,*[q/255 for q in v])
    g.new_path(); g.arc(x,y,r,0,7); g.set_source(p); g.fill()
NEG,AMA=(8,8,10),(255,196,0)
def cuerpo():  # forma propia: dos asas cortas y el borde de arriba en flecha
    g.new_path(); g.move_to(168,69); g.curve_to(150,69,146,62,126,62); g.curve_to(98,62,82,80,80,108); g.curve_to(79,130,80,158,88,176); g.curve_to(92,187,106,187,113,176)
    g.curve_to(119,166,124,156,138,156); g.line_to(214,156); g.curve_to(228,156,233,166,239,176); g.curve_to(246,187,260,187,264,176)
    g.curve_to(272,158,273,130,272,108); g.curve_to(270,80,254,62,226,62); g.curve_to(206,62,186,69,168,69); g.close_path()
for x,t in ((95,'L'),(227,'R')): caja(x,46,30,30,7); grad(0,46,0,66,(255,214,60),(214,140,0)); g.fill_preserve(); rgb(NEG); g.set_line_width(1.6); g.stroke(); letra(t,x+15,54.5,9,NEG)
caja(153,146,30,29,6); grad(0,156,0,175,(170,104,0),(255,206,40)); g.fill_preserve(); rgb(NEG); g.set_line_width(1.6); g.stroke(); letra('Z',168,166.5,10,NEG)
cuerpo(); rgb(NEG); g.set_line_width(4.4); g.stroke_preserve(); grad(0,62,0,186,(84,84,94),(50,50,58),(34,34,40),(26,26,32)); g.fill()
g.save(); cuerpo(); g.clip()
for k in range(5):                                       # franjas de avispa en las asas
    for m in (1,-1):
        g.save(); g.translate(176,0); g.scale(m,1); y=151+k*9; g.move_to(-100,y+6); g.line_to(-60,y-6); g.line_to(-60,y-1.5); g.line_to(-100,y+10.5); g.close_path(); g.restore(); rgb((226,150,0)); g.fill()
g.restore()
cuerpo(); g.save(); g.clip(); cuerpo(); rgb(AMA); g.set_line_width(3.4); g.stroke(); g.restore()
g.new_path()
for x,y,t in ((112,93,21),(141,131,18.5),(235,103,27)): g.new_path(); g.arc(x,y,t,0,7); grad(0,y-t,0,y+t,(10,10,14),(44,44,52)); g.fill_preserve(); rgb((92,92,102)); g.set_line_width(1); g.stroke()
# la avispa del rotulo
R=open('rotulo.py').read(); av=R[R.index('def elip('):R.index('s.flush(); im=')].replace('g.translate(186,27); g.rotate(-.10); g.scale(1.08,1.08)','g.translate(171,84); g.scale(.6,.6)').replace('((-6,62),(0,92),(6,74))','()').replace('def cuerpo','def avispa').replace('cuerpo()','avispa()')
exec(av,dict(g=g,math=math,NE=(.03,.03,.04),AM=(1,.8,.05),RO=(.9,.08,.08),BL=(1,1,1)))
a,b=5,14                                               # cruceta
g.new_path()
for i,(x,y) in enumerate(((-a,-b),(a,-b),(a,-a),(b,-a),(b,a),(a,a),(a,b),(-a,b),(-a,a),(-b,a),(-b,-a),(-a,-a))): (g.move_to if i==0 else g.line_to)(141+x,131+y)
g.close_path(); rgb(NEG); g.set_line_width(2.4); g.set_line_join(c.LINE_JOIN_ROUND); g.stroke_preserve(); grad(129,117,153,145,(150,150,160),(96,96,106),(62,62,70)); g.fill()
for k in range(4): g.save(); g.translate(141,131); g.rotate(k*math.pi/2); g.move_to(0,-12.2); g.line_to(2.8,-7.8); g.line_to(-2.8,-7.8); g.close_path(); rgb((24,24,28)); g.fill(); g.restore()
g.new_path(); g.arc(141,131,2.4,0,7); rgb((58,58,66)); g.fill()
bola(174,109,5.5,(222,20,20),(120,0,0),(255,170,160)); letra('START',174,121,5.8,(230,230,230))
bola(112,93,15.5,(50,50,58),(20,20,24),(96,96,106)); bola(112,93,10.5,(196,198,206),(120,122,132),(250,250,250)); g.new_path(); g.arc(112,93,6,0,7); rgb((150,152,162)); g.set_line_width(1); g.stroke()   # palanca
for x,y,k in ((236,87,0),(252,103,1),(236,119,2),(220,103,3)):
    bola(x,y,7,(250,196,0),(190,112,0),(255,246,170)); g.save(); g.translate(x,y); g.rotate(k*math.pi/2); g.move_to(0,-3.8); g.line_to(3.7,2.4); g.line_to(-3.7,2.4); g.close_path(); rgb((70,40,0)); g.fill(); g.restore()
bola(196,119,8,(0,150,60),(0,78,30),(150,240,180)); letra('B',196,119,9.5); bola(212,135,9,(28,80,226),(8,34,130),(160,196,255)); letra('A',212,135,10.5)
s.flush(); im=Image.frombuffer('RGBA',(W*E,H*E),bytes(s.get_data()),'raw','BGRa',s.get_stride(),1).convert('RGB').resize((W,H),Image.LANCZOS)
q=(np.array(im).astype(int)>>3); T=q.reshape(28,8,44,8,3).transpose(0,2,1,3,4).reshape(-1,64,3); NP=4
# cuatro paletas: se reparten los cuadros por el color y se afinan unas vueltas (se queda el mejor de varios comienzos)
def paleta(px):
    if not len(px): px=np.array([FONDO])>>3
    f=Image.fromarray((np.array(px).reshape(-1,1,3)*8+4).astype('u1')).quantize(14,kmeans=8,dither=0)
    p=np.array((f.getpalette()+[0]*42)[:42]).reshape(-1,3)>>3; return np.vstack([np.array(FONDO)>>3,p])
liso=(T==T[0]).all((1,2)); V=T[~liso]; mejor=None
for semilla in range(6):
    gr=np.random.default_rng(semilla).integers(0,NP,len(V))
    for v in range(14):
        P=[paleta(V[gr==k].reshape(-1,3)) for k in range(NP)]; D=np.array([((V[:,:,None]-p[None,None])**2).sum(3).min(2).sum(1) for p in P]); gr=D.argmin(0)
    if mejor is None or D.min(0).sum()<mejor[0]: mejor=(D.min(0).sum(),P,gr)
P=mejor[1]; gr=np.zeros(len(T),int); gr[~liso]=mejor[2]; print('error medio',mejor[0]/len(V)/64)
ix=np.array([((T[i][:,None]-P[gr[i]][None])**2).sum(2).argmin(1)+1 for i in range(len(T))])
figs={}; mapa=[]
for i in range(len(T)):
    b=bytes(ix[i][j]<<4|ix[i][j+1] for j in range(0,64,2)); mapa.append((figs.setdefault(b,len(figs)),int(gr[i])))
pal=[[0]+[int(r)|int(gg)<<5|int(b)<<10|0x8000 for r,gg,b in p] for p in P]
o=struct.pack('>H',len(figs))+b''.join(struct.pack('>16H',*p) for p in pal)+b''.join(struct.pack('>H',f|k<<12) for f,k in mapa)+b''.join(figs)
open('../datos/mando.bin','wb').write(o); print(len(figs),'figuras,',len(o),'octetos')
if len(sys.argv)>1:
    r=np.zeros((H,W,3),'u1')
    for i in range(len(T)): y,x=divmod(i,44); r[y*8:y*8+8,x*8:x*8+8]=(P[gr[i]][ix[i]-1]*8).reshape(8,8,3)
    Image.fromarray(r).resize((W*4,H*4),0).save(sys.argv[1])
