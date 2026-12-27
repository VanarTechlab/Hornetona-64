//go:build gui && windows

package main

// "Instalar Hornetona 64.exe": la ventana. Solo usa la API de Windows, sin programas ni archivos aparte.

import (
	"bytes"
	_ "embed"
	"image"
	"image/png"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"sync"
	"syscall"
	"unicode/utf16"
	"unsafe"
)

//go:embed cabecera.png
var cabeceraPNG []byte

func init() { runtime.LockOSThread() }

func dll(n string) *syscall.LazyDLL { return syscall.NewLazyDLL(n + ".dll") }

var (
	user, gdi, dlg, shell, comctl, kernel, ole = dll("user32"), dll("gdi32"), dll("comdlg32"), dll("shell32"), dll("comctl32"), dll("kernel32"), dll("ole32")
	procs                                      = map[string]*syscall.LazyProc{}
)

func llama(d *syscall.LazyDLL, n string, a ...uintptr) uintptr {
	p := procs[n]
	if p == nil {
		p = d.NewProc(n)
		procs[n] = p
	}
	r, _, _ := p.Call(a...)
	return r
}

const (
	hijo, visible, borde, barra, tab  = 0x40000000, 0x10000000, 0x00800000, 0x00200000, 0x00010000
	wmDestroy, wmClose, wmErase       = 0x02, 0x10, 0x14
	wmFont, wmCommand, wmStatic       = 0x30, 0x111, 0x138
	wmIcono, wmSuelta                 = 0x80, 0x233
	wmAviso, wmAvance, wmFin          = 0x8001, 0x8002, 0x8003
	idBuscar, idElegir, idCrear       = 101, 102, 103
	idIdioma, idAyuda                 = 104, 105
	iconoMal, iconoOjo, iconoBien, si = 0x10, 0x30, 0x40, 0x4
	anchoV, altoV, altoCab            = 640, 664, 170
)

type claseVentana struct {
	tam, estilo                uint32
	proc                       uintptr
	x1, x2                     int32
	inst, icono, cursor, fondo uintptr
	menu, nombre               *uint16
	iconoP                     uintptr
}
type mensaje struct {
	h      uintptr
	m      uint32
	w, l   uintptr
	t      uint32
	x, y   int32
	propio uint32
}
type rect struct{ x0, y0, x1, y1 int32 }
type abrir struct {
	tam             uint32
	duena, inst     uintptr
	filtro, filtroP *uint16
	maxF, cual      uint32
	arch            *uint16
	maxA            uint32
	tit             *uint16
	maxT            uint32
	dir, titulo     *uint16
	marcas          uint32
	o1, o2          uint16
	ext             *uint16
	dato, gancho    uintptr
	plant           *uint16
	p1              uintptr
	p2, marcasEx    uint32
}
type carpeta struct {
	duena, raiz    uintptr
	nombre, titulo *uint16
	marcas         uint32
	fn, l          uintptr
	img            int32
}
type mapaBits struct {
	tam         uint32
	an, al      int32
	planos, bpp uint16
	comp, bytes uint32
	x, y        int32
	c1, c2      uint32
}

var (
	inst, win                                     uintptr
	hDisco, hDest, hCrear, hBarra, hTexto, hLegal uintptr
	hBuscar, hElegir, hIdioma, hAyuda, hT1, hT2   uintptr
	letra, letraB, letraP, letraM, fondoV, fondoT uintptr
	escala                                        = 96
	cab                                           []byte // cabecera ya a su tamano, 4 octetos por punto
	base                                          string
	trabajando, conAyuda                          bool
	cerrojo                                       sync.Mutex
	cola                                          []string
	avanceV                                       int
	hecha                                         string
	fallo                                         error
)

func u16(s string) *uint16 {
	p, err := syscall.UTF16PtrFromString(strings.ReplaceAll(s, "\x00", ""))
	if err != nil {
		return new(uint16)
	}
	return p
}

// pt da la direccion de p para Windows y guarda una referencia: asi Go ni lo mueve ni lo borra mientras se usa.
var vivos [512]any
var turnoV int

func pt[T any](p *T) uintptr {
	turnoV = (turnoV + 1) % len(vivos)
	vivos[turnoV] = p
	return uintptr(unsafe.Pointer(p))
}

func e(v int) int                      { return v * escala / 96 }
func ponTexto(h uintptr, s string)     { llama(user, "SetWindowTextW", h, pt(u16(s))) }
func manda(h, m, w, l uintptr) uintptr { return llama(user, "SendMessageW", h, m, w, l) }
func pregunta(t string, m uintptr) bool {
	return llama(user, "MessageBoxW", win, pt(u16(t)), pt(u16("Hornetona 64")), m) == 6
}
func leeTexto(h uintptr) string {
	b := make([]uint16, llama(user, "GetWindowTextLengthW", h)+2)
	llama(user, "GetWindowTextW", h, pt(&b[0]), uintptr(len(b)-1))
	return strings.Trim(strings.TrimSpace(syscall.UTF16ToString(b)), `"`)
}
func escribe(s string) {
	n := llama(user, "GetWindowTextLengthW", hTexto)
	manda(hTexto, 0xB1, n, n)
	manda(hTexto, 0xC2, 0, pt(u16(strings.ReplaceAll(s, "\n", "\r\n")+"\r\n")))
}
func crea(clase, t string, estilo, x, y, w, h, id int, f uintptr) uintptr {
	c := llama(user, "CreateWindowExW", 0, pt(u16(clase)), pt(u16(t)), uintptr(hijo|visible|estilo), uintptr(e(x)), uintptr(e(y)), uintptr(e(w)), uintptr(e(h)), win, uintptr(id), inst, 0)
	manda(c, wmFont, f, 1)
	return c
}

// buscaDisco propone una imagen del juego que este junto al instalador.
func buscaDisco() string {
	for _, d := range []string{base, filepath.Dir(base)} {
		for _, x := range []string{"*.chd", "*.cue"} {
			l, _ := filepath.Glob(filepath.Join(d, x))
			for _, f := range l {
				if strings.Contains(strings.ToLower(filepath.Base(f)), "daytona") {
					return f
				}
			}
		}
	}
	return ""
}
func destino() string {
	if strings.HasPrefix(strings.ToLower(base), strings.ToLower(filepath.Clean(os.TempDir()))) { // abierto sin descomprimir el zip
		return filepath.Join(os.Getenv("USERPROFILE"), "Documents", "Hornetona 64")
	}
	return base
}

func eligeDisco() {
	b := make([]uint16, 2048)
	var f []uint16
	for _, s := range []string{tr("Imagen de disco (.chd, .cue)", "Disc image (.chd, .cue)"), "*.chd;*.cue", tr("Todos los archivos", "All files"), "*.*", ""} {
		f = append(append(f, utf16.Encode([]rune(s))...), 0)
	}
	o := abrir{duena: win, filtro: &f[0], arch: &b[0], maxA: uint32(len(b)), marcas: 0x1000 | 0x800 | 0x8,
		titulo: u16(tr("Elige la imagen de tu Daytona USA (USA) de Sega Saturn", "Choose the image of your Daytona USA (USA) for Sega Saturn"))}
	o.tam = uint32(unsafe.Sizeof(o))
	if llama(dlg, "GetOpenFileNameW", pt(&o)) != 0 {
		ponTexto(hDisco, syscall.UTF16ToString(b))
	}
}
func eligeDestino() {
	n := make([]uint16, 1024)
	c := carpeta{duena: win, nombre: &n[0], marcas: 0x41, titulo: u16(tr("¿Dónde guardo la ROM? Una carpeta o la tarjeta SD del cartucho", "Where should the ROM go? A folder or the cartridge's SD card"))}
	if id := llama(shell, "SHBrowseForFolderW", pt(&c)); id != 0 {
		if llama(shell, "SHGetPathFromIDListW", id, pt(&n[0])) != 0 {
			ponTexto(hDest, syscall.UTF16ToString(n))
		}
		llama(ole, "CoTaskMemFree", id)
	}
}

func ayuda() {
	conAyuda = true
	ponTexto(hTexto, strings.ReplaceAll(tr(ayudaEs, ayudaEn), "\n", "\r\n"))
	manda(hTexto, 0xB1, 0, 0)
	manda(hTexto, 0xB7, 0, 0)
}
func textos() {
	ponTexto(win, tr("Hornetona 64 "+version+" - Instalador", "Hornetona 64 "+version+" - Installer"))
	ponTexto(hIdioma, tr("English", "Español"))
	ponTexto(hT1, tr("1.  Tu disco de Daytona USA (USA) de Saturn: .chd, o .cue con su .bin", "1.  Your Daytona USA (USA) Saturn disc: .chd, or .cue with its .bin"))
	ponTexto(hT2, tr("2.  Dónde guardar la ROM: una carpeta o la tarjeta SD del cartucho", "2.  Where to save the ROM: a folder or the cartridge's SD card"))
	ponTexto(hBuscar, tr("Buscar...", "Browse..."))
	ponTexto(hElegir, tr("Elegir...", "Choose..."))
	ponTexto(hCrear, tr("3.  CREAR LA ROM", "3.  CREATE THE ROM"))
	ponTexto(hAyuda, tr("Instrucciones", "Instructions"))
	ponTexto(hLegal, tr(legalEs, legalEn))
	if conAyuda {
		ayuda()
	}
}

func habilita(on uintptr) {
	for _, h := range []uintptr{hDisco, hDest, hCrear, hBuscar, hElegir, hIdioma, hAyuda} {
		llama(user, "EnableWindow", h, on)
	}
}
func empieza() {
	d, c := leeTexto(hDisco), leeTexto(hDest)
	if d == "" || !existe(d) {
		pregunta(tr("Falta tu disco.\n\nPulsa \"Buscar...\" y elige la imagen de tu Daytona USA (USA) de Sega Saturn: el .chd, o el .cue que va con su .bin.", "Your disc is missing.\n\nPress \"Browse...\" and choose the image of your Daytona USA (USA) for Sega Saturn: the .chd, or the .cue that goes with its .bin."), iconoOjo)
		return
	}
	if c == "" {
		pregunta(tr("Falta decir dónde guardar la ROM.\n\nPulsa \"Elegir...\".", "Say where to save the ROM.\n\nPress \"Choose...\"."), iconoOjo)
		return
	}
	if existe(filepath.Join(c, nombreROM)) && !pregunta(tr("En esa carpeta ya hay un "+nombreROM+".\n\n¿Lo reemplazo? Tus partidas no están en ese archivo, no se pierden.", "There is already a "+nombreROM+" in that folder.\n\nReplace it? Your saved games are not in that file, they will not be lost."), iconoOjo|si) {
		return
	}
	conAyuda, trabajando = false, true
	ponTexto(hTexto, "")
	habilita(0)
	go func() {
		avisa := func(s string) {
			cerrojo.Lock()
			cola = append(cola, s)
			cerrojo.Unlock()
			postea(wmAviso)
		}
		r, err := instala(d, c, avisa, func(v int) {
			cerrojo.Lock()
			avanceV = max(avanceV, v)
			cerrojo.Unlock()
			postea(wmAvance)
		})
		cerrojo.Lock()
		hecha, fallo = r, err
		cerrojo.Unlock()
		postea(wmFin)
	}()
}

var pPostea = user.NewProc("PostMessageW") // se usa desde otros hilos: no pasa por el mapa de llama()
func postea(m uintptr)                     { pPostea.Call(win, m, 0, 0) }

func acaba() {
	trabajando = false
	habilita(1)
	if fallo != nil {
		manda(hBarra, 0x402, 0, 0)
		escribe("\nERROR: " + fallo.Error() + ".")
		pregunta(tr("No se pudo crear la ROM:\n\n", "The ROM could not be created:\n\n")+fallo.Error()+".", iconoMal)
	} else {
		escribe(tr("\nGuardada en: "+hecha+"\n\nAHORA:\n - Copia "+nombreROM+" a la tarjeta SD de tu cartucho, o ábrela en ares.\n - En la consola hace falta el EXPANSION PAK.\n - Si sale SAVE FAILED al guardar, activa el guardado SRAM del cartucho o pon un Controller Pak.\n - El botón \"Instrucciones\" tiene los controles.",
			"\nSaved to: "+hecha+"\n\nNOW:\n - Copy "+nombreROM+" to your cartridge's SD card, or open it in ares.\n - The console needs the EXPANSION PAK.\n - If you see SAVE FAILED when saving, turn on the cartridge's SRAM saving or insert a Controller Pak.\n - The \"Instructions\" button has the controls."))
		if pregunta(tr("¡Listo! La ROM está en:\n\n"+hecha+"\n\n¿Abro la carpeta?", "Done! The ROM is in:\n\n"+hecha+"\n\nOpen the folder?"), iconoBien|si) {
			llama(shell, "ShellExecuteW", win, 0, pt(u16("explorer.exe")), pt(u16(`/select,"`+hecha+`"`)), 0, 1)
		}
	}
	cerrojo.Lock()
	avanceV = 0
	cerrojo.Unlock()
}

// cabecera reduce el dibujo al tamano de la pantalla, promediando.
func cabecera() {
	im, err := png.Decode(bytes.NewReader(cabeceraPNG))
	if err != nil {
		return
	}
	b, w, h := im.Bounds(), e(anchoV), e(altoCab)
	r, ok := im.(*image.RGBA)
	cab = make([]byte, w*h*4)
	for y := 0; y < h; y++ {
		for x := 0; x < w; x++ {
			var s [3]int
			n := 0
			for v := y * b.Dy() / h; v < max(y*b.Dy()/h+1, (y+1)*b.Dy()/h); v++ {
				for u := x * b.Dx() / w; u < max(x*b.Dx()/w+1, (x+1)*b.Dx()/w); u++ {
					if ok {
						i := r.PixOffset(u, v)
						s[0], s[1], s[2] = s[0]+int(r.Pix[i]), s[1]+int(r.Pix[i+1]), s[2]+int(r.Pix[i+2])
					} else {
						a, g, z, _ := im.At(u, v).RGBA()
						s[0], s[1], s[2] = s[0]+int(a>>8), s[1]+int(g>>8), s[2]+int(z>>8)
					}
					n++
				}
			}
			i := (y*w + x) * 4
			cab[i], cab[i+1], cab[i+2] = byte(s[2]/n), byte(s[1]/n), byte(s[0]/n)
		}
	}
}

func proc(h, m, w, l uintptr) uintptr {
	switch m {
	case wmErase:
		var r rect
		llama(user, "GetClientRect", h, pt(&r))
		llama(user, "FillRect", w, pt(&r), fondoV)
		if len(cab) > 0 {
			bi := mapaBits{tam: 40, an: int32(e(anchoV)), al: -int32(e(altoCab)), planos: 1, bpp: 32}
			llama(gdi, "SetDIBitsToDevice", w, 0, 0, uintptr(e(anchoV)), uintptr(e(altoCab)), 0, 0, 0, uintptr(e(altoCab)), pt(&cab[0]), pt(&bi), 0)
		}
		return 1
	case wmStatic: // tambien los cuadros de solo lectura
		if l == hTexto {
			llama(gdi, "SetBkColor", w, 0xFFFFFF)
			llama(gdi, "SetTextColor", w, 0x201C1A)
			return fondoT
		}
		llama(gdi, "SetBkColor", w, 0xF8F8F8)
		llama(gdi, "SetTextColor", w, 0x201C1A)
		return fondoV
	case wmSuelta:
		b := make([]uint16, 2048)
		if !trabajando && llama(shell, "DragQueryFileW", w, 0, pt(&b[0]), uintptr(len(b))) != 0 {
			ponTexto(hDisco, syscall.UTF16ToString(b))
		}
		llama(shell, "DragFinish", w)
		return 0
	case wmCommand:
		if trabajando {
			return 0
		}
		switch w & 0xffff {
		case idBuscar:
			eligeDisco()
		case idElegir:
			eligeDestino()
		case idCrear:
			empieza()
		case idAyuda:
			ayuda()
		case idIdioma:
			if idioma == "es" {
				idioma = "en"
			} else {
				idioma = "es"
			}
			textos()
		}
		return 0
	case wmAviso:
		cerrojo.Lock()
		q := cola
		cola = nil
		cerrojo.Unlock()
		for _, s := range q {
			escribe(s)
		}
		return 0
	case wmAvance:
		cerrojo.Lock()
		v := avanceV
		cerrojo.Unlock()
		manda(hBarra, 0x402, uintptr(v), 0)
		return 0
	case wmFin:
		acaba()
		return 0
	case wmClose:
		if trabajando && !pregunta(tr("Aún se está creando la ROM. ¿Cierro de todas formas?", "The ROM is still being created. Close anyway?"), iconoOjo|si) {
			return 0
		}
		llama(user, "DestroyWindow", h)
		return 0
	case wmDestroy:
		llama(user, "PostQuitMessage", 0)
		return 0
	}
	return llama(user, "DefWindowProcW", h, m, w, l)
}

func main() {
	if llama(kernel, "GetUserDefaultUILanguage")&0x3ff != 0x0a { // 0x0a: espanol
		idioma = "en"
	}
	cc := [2]uint32{8, 0x20}
	llama(comctl, "InitCommonControlsEx", pt(&cc[0]))
	llama(ole, "CoInitialize", 0)
	x, _ := os.Executable()
	base = filepath.Dir(x)
	inst = llama(kernel, "GetModuleHandleW", 0)
	dc := llama(user, "GetDC", 0)
	escala = int(llama(gdi, "GetDeviceCaps", dc, 90))
	alto := int(llama(gdi, "GetDeviceCaps", dc, 10))
	llama(user, "ReleaseDC", 0, dc)
	if escala < 96 {
		escala = 96
	}
	if m := (alto - 90) * 96 / altoV; escala > m && m >= 96 { // que quepa en la pantalla
		escala = m
	}
	cabecera()
	fondoV, fondoT = llama(gdi, "CreateSolidBrush", 0xF8F8F8), llama(gdi, "CreateSolidBrush", 0xFFFFFF)
	fuente := func(n string, t, peso int) uintptr {
		return llama(gdi, "CreateFontW", uintptr(-e(t)), 0, 0, 0, uintptr(peso), 0, 0, 0, 1, 0, 0, 5, 0, pt(u16(n)))
	}
	letra, letraB, letraP, letraM = fuente("Segoe UI", 14, 400), fuente("Segoe UI", 14, 700), fuente("Segoe UI", 11, 400), fuente("Consolas", 12, 400)
	c := claseVentana{proc: syscall.NewCallback(proc), inst: inst, icono: llama(user, "LoadImageW", inst, 1, 1, uintptr(e(32)), uintptr(e(32)), 0),
		iconoP: llama(user, "LoadImageW", inst, 1, 1, uintptr(e(16)), uintptr(e(16)), 0), cursor: llama(user, "LoadCursorW", 0, 32512), fondo: fondoV, nombre: u16("Hornetona64Instalador")}
	c.tam = uint32(unsafe.Sizeof(c))
	llama(user, "RegisterClassExW", pt(&c))
	const estilo = 0x00C00000 | 0x00080000 | 0x00020000 | 0x02000000
	r := rect{0, 0, int32(e(anchoV)), int32(e(altoV))}
	llama(user, "AdjustWindowRect", pt(&r), estilo, 0)
	win = llama(user, "CreateWindowExW", 0x10, pt(c.nombre), pt(u16("Hornetona 64")), estilo, 0x80000000, 0x80000000, uintptr(r.x1-r.x0), uintptr(r.y1-r.y0), 0, 0, inst, 0)
	hIdioma = crea("BUTTON", "", tab, 540, 8, 90, 24, idIdioma, letra)
	y := altoCab + 10
	hT1 = crea("STATIC", "", 0, 20, y, 600, 20, 0, letraB)
	disco := buscaDisco()
	if len(os.Args) > 1 {
		disco = os.Args[1]
	}
	hDisco = crea("EDIT", disco, borde|tab|0x80, 20, y+22, 486, 24, 0, letra)
	hBuscar = crea("BUTTON", "", tab, 514, y+21, 106, 26, idBuscar, letra)
	y += 56
	hT2 = crea("STATIC", "", 0, 20, y, 600, 20, 0, letraB)
	hDest = crea("EDIT", destino(), borde|tab|0x80, 20, y+22, 486, 24, 0, letra)
	hElegir = crea("BUTTON", "", tab, 514, y+21, 106, 26, idElegir, letra)
	y += 58
	hCrear = crea("BUTTON", "", tab, 170, y, 300, 38, idCrear, letraB)
	hAyuda = crea("BUTTON", "", tab, 514, y+6, 106, 26, idAyuda, letra)
	y += 46
	hBarra = crea("msctls_progress32", "", 0, 20, y, 600, 14, 0, letra)
	manda(hBarra, 0x401, 0, 100<<16)
	y += 22
	hTexto = crea("EDIT", "", borde|barra|0x4|0x40|0x800, 20, y, 600, altoV-y-80, 0, letraM)
	hLegal = crea("STATIC", "", 0, 20, altoV-72, 600, 66, 0, letraP)
	conAyuda = true
	textos()
	llama(user, "ShowWindow", win, 1)
	llama(user, "SetFocus", hBuscar)
	var m mensaje
	for int32(llama(user, "GetMessageW", pt(&m), 0, 0, 0)) > 0 {
		if llama(user, "IsDialogMessageW", win, pt(&m)) == 0 {
			llama(user, "TranslateMessage", pt(&m))
			llama(user, "DispatchMessageW", pt(&m))
		}
	}
}
