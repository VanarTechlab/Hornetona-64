#pragma once
// Guardado en la SRAM del cartucho (256 Kbit): la memoria interna de la Saturn, tal cual.
namespace guarda { void init(); void campo(); extern int estado; }  // estado: 0 sin SRAM, 1 vacia, 2 con datos, 3 guardado, 4 fallo
