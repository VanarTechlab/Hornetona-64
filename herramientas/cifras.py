# cifras.py salida.h : el 6 y el 4 con la letra del menu principal (3x4 cuadros de 8x8, 4 bits por punto) para "N64 MODE"
import sys
W,H=24,32
def base(): return [[0]*W for _ in range(H)]
def caja(f,x0,y0,x1,y1,v=1):
    for y in range(y0,y1+1):
        for x in range(x0,x1+1): f[y][x]=v
def chaflan(f,x,y,dx,dy,n):  # esquina recortada en diagonal
    for i in range(n):
        for j in range(n-i): f[y+dy*i][x+dx*j]=0
seis=base(); caja(seis,1,3,21,27); caja(seis,6,8,21,12,0); caja(seis,17,3,21,9); caja(seis,6,18,16,22,0)
for x,y,dx,dy in ((1,3,1,1),(21,3,-1,1),(1,27,1,-1),(21,27,-1,-1),(21,13,-1,1)): chaflan(seis,x,y,dx,dy,4)
for x,y in ((6,8),(6,18),(16,18),(6,22),(16,22)): seis[y][x]=1
cuatro=base(); caja(cuatro,1,3,5,19); caja(cuatro,1,15,21,19); caja(cuatro,13,3,17,27); chaflan(cuatro,1,19,1,-1,2)
def tinta(f):
    o=base()
    for y in range(H):
        for x in range(W):
            if f[y][x]: o[y][x]=14; continue
            for dy in range(-1,3):
                for dx in range(-1,3):
                    if abs(dx-.5)+abs(dy-.5)>=3: continue
                    if 0<=y-dy<H and 0<=x-dx<W and f[y-dy][x-dx]: o[y][x]=1
    return o
t=[]
for f in (seis,cuatro):
    o=tinta(f); print('\n'.join(''.join('.1e'[(v>0)+(v>1)] for v in r) for r in o)+'\n')
    for cy in range(4):
        for cx in range(3): t.append([int(''.join('%x'%o[cy*8+j][cx*8+i] for i in range(8)),16) for j in range(8)])
open(sys.argv[1],'w').write("// Hecho por cifras.py\n#pragma once\ninline const unsigned kCifras[24][8] = {\n"+",\n".join("{"+",".join("0x%08x"%v for v in c)+"}" for c in t)+"};\n")
