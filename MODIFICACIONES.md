# Qué cambia respecto a Hornet

Hornetona 64 es una versión modificada de [Hornet](https://github.com/danisandoval/Hornet) (GPLv3), hecha por Vanar en diciembre de 2026.
Los archivos de `hornet/` se usan tal cual. Los de `src/game/` sustituyen a los del mismo nombre de Hornet.

- **Plataforma:** Nintendo 64 con Expansion Pak, sobre libdragon.
- **Dibujado:** VDP1 y VDP2 de la Saturn llevados al RDP, y circuito lejano dibujado por el RSP con Tiny3D y búfer de profundidad.
- **Distancia:** más circuito visible que en Saturn, con la visibilidad calculada de antemano (`datos/vis*.bin`).
- **Sonido:** el chip de la Saturn en el RSP y la música en ADPCM.
- **Partida:** guardado en SRAM y Controller Pak.
- **Mandos:** controles de N64, marchas en los botones C y vibración con Rumble Pak.
- **Key Configuration:** mando propio (Hornetona) con los botones de la N64 y cada letrero junto a su botón.
- **Modos:** N64 Mode en lugar de Saturn Mode, y dos jugadores a pantalla partida con 12 rivales.
- **Aspecto:** título, menús y botones propios, suavizado de texturas y tres carteles propios en la pista intermedia.
- **Instalador:** programa de Windows que crea la ROM con los datos del disco del jugador.
