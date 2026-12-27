# Compilar Hornetona 64

Hace falta Linux (o WSL), tu disco de Daytona USA (USA) de Sega Saturn en .chd o .cue + .bin, y Go 1.22 o posterior.

1. **libdragon**, rama `preview`, commit `39d0d6096130836a65710da6730290701d060272`, con el parche
   `herramientas/libdragon.patch` aplicado (`git apply`) antes de compilarla. Exporta `N64_INST` con su carpeta.
2. **Datos de tu disco** (no se incluyen ni se suben): `cd instalador && go run . datos "tu disco.chd" ../datos`
3. **La ROM:** `make` crea `hornetona64.z64`.
4. **El instalador:** `cd instalador && go run . base ../hornetona64.z64 ../datos && sh crear_exe.sh`.
   `base.bin` es la ROM con los datos del disco puestos a cero.

`make PRUEBA=0` (o 1, 2; con `DOS=1`, a dos jugadores) crea la ROM con un piloto automático en esa pista, para comprobarla en ares.

## Dónde está cada cosa

| Carpeta | Contenido |
|---|---|
| `src/main.cpp` | arranque, reloj, mandos y presentación de cada imagen |
| `src/video.cpp` | el dibujo de la Saturn (VDP1 y VDP2) en el RDP, menús y marcadores |
| `src/campo.cpp` | el circuito lejano, dibujado por el RSP con Tiny3D y búfer de profundidad |
| `src/game/dos.cpp` | dos jugadores a pantalla partida |
| `src/game/` (resto) | archivos de Hornet adaptados: sustituyen a los del mismo nombre de `hornet/` |
| `src/snd/` | sonido: el chip de la Saturn en el RSP y la música en ADPCM |
| `src/sat/`, `src/inc/` | memoria y BIOS de la Saturn, versión ligera para la N64 |
| `src/guarda.cpp`, `src/vibra.cpp` | partida (SRAM y Controller Pak) y Rumble Pak |
| `hornet/` | los archivos de Hornet que se usan tal cual |
| `tiny3d/` | Tiny3D (MIT), sin cambios |
| `capturas/` | imágenes del README |
| `datos/vis*.bin` | qué se ve desde cada punto del circuito, calculado con `herramientas/visibilidad/` |
| `datos/hud*.font64` | letra de los marcadores a dos jugadores (FreeSans, GPLv3) |
| `src/game/mando.cpp`, `datos/mando.bin` | pantalla Key Configuration con el mando propio de Hornetona 64 |
| `src/letreros.cpp`, `datos/letreros.bin` | carteles propios de la pista intermedia (Belial 64, Golden Balloon 3DS y Hornetona 64) |
| `herramientas/` | dibujos propios (rótulo, icono, carteles, letras y cifras de los menús) y el parche de libdragon |
| `instalador/` | el instalador de Windows (Go, sin dependencias externas en el PC del jugador) |
