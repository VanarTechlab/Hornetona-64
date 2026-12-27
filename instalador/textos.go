package main

// Instrucciones que salen en la ventana (y las mismas, en LEEME.txt).

const ayudaEs = `QUÉ NECESITAS
 - La imagen de TU disco de Daytona USA para Sega Saturn, versión USA:
   un archivo .chd, o un .cue con su .bin (o sus .bin) en la misma carpeta.
   Un .iso no sirve, porque no lleva la música.
 - Una Nintendo 64 con EXPANSION PAK y un cartucho flash (EverDrive, ED64...),
   o un emulador como ares.

CÓMO SE HACE
 1. Pulsa "Buscar..." y elige tu .chd o tu .cue. También puedes arrastrarlo aquí.
 2. Pulsa "Elegir..." y di dónde guardar la ROM: una carpeta o la SD del cartucho.
 3. Pulsa "CREAR LA ROM" y espera: tarda alrededor de un minuto.
 4. Copia hornetona64.z64 a la tarjeta SD del cartucho (si no la guardaste ya ahí) y juega.

SI NO GUARDA LA PARTIDA
 El juego guarda en el cartucho (SRAM) y en el Controller Pak, si hay uno puesto.
 Si sale SAVE FAILED, activa el guardado SRAM (Force SRAM) en el menú del cartucho
 o pon un Controller Pak en cualquiera de los mandos.

CONTROLES
 Palanca o cruceta ....... girar
 A / B ................... acelerar / frenar
 L / R ................... acercar / alejar la cámara (cuatro vistas)
 C arriba / C abajo ...... subir / bajar marcha (con cambio manual)
 START ................... pausa. Ahí, C izquierda + C arriba + C derecha a la vez
                           reinicia la carrera, y B vuelve al menú
 L + C abajo ............. vibración sí / no (Rumble Pak)
 L + cruceta abajo ....... suavizado de texturas sí / no
 Dos jugadores ........... menú principal, MULTIPLAYER, con un mando en el puerto 2
 Los botones se pueden cambiar en OPTIONS.
`

const ayudaEn = `WHAT YOU NEED
 - The image of YOUR Daytona USA disc for Sega Saturn, USA version:
   a .chd file, or a .cue with its .bin (or .bin files) in the same folder.
   An .iso will not work, because it does not contain the music.
 - A Nintendo 64 with the EXPANSION PAK and a flash cartridge (EverDrive, ED64...),
   or an emulator such as ares.

HOW TO DO IT
 1. Press "Browse..." and choose your .chd or .cue. You can also drag it onto this window.
 2. Press "Choose..." and say where to save the ROM: a folder or the cartridge's SD.
 3. Press "CREATE THE ROM" and wait: it takes about a minute.
 4. Copy hornetona64.z64 to the cartridge's SD card (if you did not save it there) and play.

IF THE GAME DOES NOT SAVE
 The game saves to the cartridge (SRAM) and to the Controller Pak, if there is one.
 If you see SAVE FAILED, turn on SRAM saving (Force SRAM) in the cartridge's menu
 or put a Controller Pak in any of the controllers.

CONTROLS
 Stick or D-pad .......... steer
 A / B ................... accelerate / brake
 L / R ................... camera closer / farther (four views)
 C up / C down ........... shift up / down (manual transmission)
 START ................... pause. There, C left + C up + C right together
                           restart the race, and B goes back to the menu
 L + C down .............. rumble on / off (Rumble Pak)
 L + D-pad down .......... texture smoothing on / off
 Two players ............. main menu, MULTIPLAYER, with a controller in port 2
 The buttons can be changed in OPTIONS.
`

const legalEs = "Hornetona 64 es GRATIS: si pagaste por él, te estafaron. Proyecto no oficial hecho por un fan (Vanar), sin relación con SEGA ni con Nintendo. " +
	"Daytona USA es una marca de SEGA. No incluye nada del juego: sale de TU disco, y la ROM es solo para tu uso personal, no la compartas. " +
	"Basado en Hornet, de danisandoval. Código libre, licencia GPLv3."
const legalEn = "Hornetona 64 is FREE: if you paid for it, you were scammed. Unofficial fan project (by Vanar), not related to SEGA or Nintendo. " +
	"Daytona USA is a trademark of SEGA. It contains nothing from the game: that comes from YOUR disc, and the ROM is for your personal use only, do not share it. " +
	"Based on Hornet, by danisandoval. Free software, GPLv3 license."
