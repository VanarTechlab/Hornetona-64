# (ejecutar en esta carpeta) letras.py salida.h : L, Y, U y 1 con la letra del menu principal, para "1 PLAYER" y "MULTIPLAYER"
import sys
exec(open('cifras.py').read().split("seis=base()")[0])
exec("def tinta"+open('cifras.py').read().split("def tinta")[1].split("t=[]")[0])
L=base(); caja(L,1,3,6,27); caja(L,1,23,20,27)
U=base(); caja(U,1,3,6,27); caja(U,16,3,21,27); caja(U,1,23,21,27); chaflan(U,1,27,1,-1,4); chaflan(U,21,27,-1,-1,4); U[22][7]=U[22][15]=1
Y=base(); caja(Y,1,3,6,12); caja(Y,16,3,21,12); caja(Y,1,13,21,17); chaflan(Y,1,17,1,-1,4); chaflan(Y,21,17,-1,-1,4); caja(Y,9,17,13,27); Y[12][7]=Y[12][15]=1
N=base(); caja(N,9,3,14,27); caja(N,5,6,9,10); chaflan(N,5,6,1,1,3)
t=[]
for f in (L,Y,U,N):
    o=tinta(f); print('\n'.join(''.join('.1e'[(v>0)+(v>1)] for v in r) for r in o)+'\n')
    for cy in range(4):
        for cx in range(3): t.append([int(''.join('%x'%o[cy*8+j][cx*8+i] for i in range(8)),16) for j in range(8)])
open(sys.argv[1],'w').write("// Hecho por letras.py\n#pragma once\ninline const unsigned kLetras[48][8] = {\n"+",\n".join("{"+",".join("0x%08x"%v for v in c)+"}" for c in t)+"};\n")
