<p align="center"><img src="capturas/logo.png" width="420" alt="Hornetona 64"></p>

# Hornetona 64 – Daytona USA para Nintendo 64

Port gratuito y no oficial de **Daytona USA** (Sega Saturn) para **Nintendo 64**, por **Vanar** ([VanarTechlab](https://www.youtube.com/@VanarTechlab)).
Basado en [Hornet](https://github.com/danisandoval/Hornet), de danisandoval.

**Versión actual: 1.0.1** · [Descargar](https://github.com/VanarTechlab/Hornetona-64/releases) · [Página del proyecto](https://vanartechlab.pages.dev/hornetona64/) · [English](#english)

> **Este repositorio no incluye nada del juego.** Necesitas tu propio disco de Daytona USA (USA) de Sega Saturn: el instalador crea la ROM en tu PC a partir de él.

| | |
|---|---|
| ![Pista principiante](capturas/principiante.jpg) | ![Pista intermedia](capturas/carteles.jpg) |
| ![Pista experta](capturas/experto.jpg) | ![Dos jugadores](capturas/dos_jugadores.jpg) |

## Qué tiene

- Las tres pistas, modos Arcade y N64, contrarreloj y récords.
- N64 Mode con cinco coches: empiezas con dos y abres los demás subiendo al podio.
- Dos jugadores a pantalla partida con 12 rivales, mapa y marcador propio.
- Unos 20 fps en consola real (unos 15 en el túnel largo con varios coches), con más distancia de dibujado que la Saturn.
- Guarda en el cartucho (SRAM) y en el Controller Pak. Compatible con Rumble Pak.
- Una sola ROM de 59 MB. Hace falta el **Expansion Pak**.

## Cómo jugar

1. Descarga y descomprime `Hornetona64_v1.0.1.zip` (en *Releases*).
2. Abre `Instalar Hornetona 64.exe` y elige la imagen de tu disco: un `.chd`, o un `.cue` con su `.bin`.
3. Pulsa **CREAR LA ROM** y copia `hornetona64.z64` a tu cartucho flash, o ábrela en ares.

Si sale SAVE FAILED, activa **Force SRAM** en el menú del cartucho o pon un Controller Pak. Para compilarlo tú, mira [COMPILAR.md](COMPILAR.md).

## Controles

| Botón | Acción |
|---|---|
| Palanca o cruceta | Girar |
| A / B | Acelerar / frenar |
| L / R | Acercar / alejar la cámara (cuatro vistas) |
| C arriba / C abajo | Subir / bajar marcha (con cambio manual) |
| START | Pausa. Ahí, B vuelve al menú y C izquierda + C arriba + C derecha reinicia la carrera |
| L + C abajo | Vibración sí / no |
| L + cruceta abajo | Suavizado de texturas sí / no |

Los botones se pueden cambiar en OPTIONS. Para dos jugadores: MULTIPLAYER en el menú principal, con un mando en el puerto 2.

## Límite conocido

En la pista experta, al salir del puente, algunos edificios lejanos aparecen de golpe.

## English

Free, unofficial port of Sega Saturn's Daytona USA to the Nintendo 64, based on Hornet. **It contains nothing from the game:** you need your own Daytona USA (USA) Saturn disc. Download the release, run `Instalar Hornetona 64.exe` (there is an *English* button), choose your `.chd` or `.cue`, and press **CREATE THE ROM**. The Expansion Pak is required. If you see SAVE FAILED, turn on Force SRAM in your flashcart's menu or insert a Controller Pak.

## Licencia y créditos

GPLv3 (ver `LICENSE`), como Hornet. Es una versión modificada: los cambios están en [MODIFICACIONES.md](MODIFICACIONES.md). Usa [libdragon](https://github.com/DragonMinded/libdragon) (Unlicense) y [Tiny3D](https://github.com/HailToDodongo/tiny3d) (MIT). Proyecto de un fan, sin relación con SEGA ni Nintendo; Daytona USA es una marca de SEGA. Las ROM creadas llevan datos del juego: no las compartas.
