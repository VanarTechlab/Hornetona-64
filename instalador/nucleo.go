package main

// Arma hornetona64.z64: la base (el motor, sin nada del juego original) mas los datos que se leen del disco del usuario.

import (
	"bytes"
	"compress/gzip"
	"crypto/sha256"
	_ "embed"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"runtime"
	"sync"
	"sync/atomic"
)

const version = "v1.0.1"
const nombreROM = "hornetona64.z64"

var idioma = "es"

func tr(es, en string) string {
	if idioma == "en" {
		return en
	}
	return es
}
func existe(p string) bool { st, err := os.Stat(p); return err == nil && !st.IsDir() }

// base.bin: la ROM con a cero los tres archivos que salen del disco. base.json: donde van y que se espera.
//
//go:embed base.bin
var baseGz []byte

//go:embed base.json
var baseJS []byte

type hueco struct {
	Pos, Largo int
	Sha        string
}
type ficha struct {
	Rom                int
	Sha                string
	Disco, Toc, Musica hueco
}

func suma(d []byte) string { h := sha256.Sum256(d); return hex.EncodeToString(h[:]) }

const pistasDaytona = 22

// datos lee del disco la pista de datos, el indice de pistas y la musica, tal como van en la ROM.
func datos(d *disco, revisa func([]byte) error, aviso func(string), avance func(int)) (dat, toc, mus []byte, err error) {
	if len(d.pistas) == 0 || d.pistas[0].audio {
		return nil, nil, nil, errors.New(tr("el disco no empieza por una pista de datos", "the disc does not start with a data track"))
	}
	p := d.pistas[0]
	dat = make([]byte, (p.fin-p.ini)*2048)
	for k := 0; k < p.fin-p.ini; k++ {
		if err = p.sector(k, dat[k*2048:(k+1)*2048]); err != nil {
			return
		}
		if k == 0 && !bytes.HasPrefix(dat, []byte("SEGA SEGASATURN")) {
			return nil, nil, nil, errors.New(tr("no es un disco de Sega Saturn", "this is not a Sega Saturn disc"))
		}
		if k%64 == 0 {
			avance(1 + k*9/(p.fin-p.ini))
		}
	}
	if revisa != nil {
		if err = revisa(dat); err != nil {
			return
		}
	}
	if len(d.pistas) != pistasDaytona {
		return nil, nil, nil, fmt.Errorf(tr("el disco tiene %d pistas y Daytona USA (USA) tiene %d: falta la música o es otra versión del juego", "the disc has %d tracks and Daytona USA (USA) has %d: the music is missing or it is another version of the game"), len(d.pistas), pistasDaytona)
	}
	toc = make([]byte, 800)
	for i, q := range d.pistas {
		binary.BigEndian.PutUint32(toc[8*(i+1):], uint32(q.ini+150))
		binary.BigEndian.PutUint32(toc[8*(i+1)+4:], uint32(q.fin+150))
	}
	aviso(tr("Convirtiendo la música (21 canciones)...", "Converting the music (21 songs)..."))
	total, hecho := int64(0), int64(0)
	for _, q := range d.pistas[1:] {
		total += int64(q.fin - q.ini)
	}
	sal := make([][]byte, len(d.pistas))
	var lee sync.Mutex // el archivo se lee por turnos
	var wg sync.WaitGroup
	var fallo atomic.Value
	turno := make(chan struct{}, max(1, runtime.NumCPU()))
	for i := 1; i < len(d.pistas); i++ {
		q := d.pistas[i]
		if !q.audio {
			return nil, nil, nil, errors.New(tr("una de las pistas de música no es de audio", "one of the music tracks is not audio"))
		}
		wg.Add(1)
		turno <- struct{}{}
		go func() {
			defer func() { <-turno; wg.Done() }()
			n := q.fin - q.ini
			iz, de := make([]int16, n*588), make([]int16, n*588)
			var s [2352]byte
			for k := 0; k < n; k++ {
				lee.Lock()
				e := q.sector(k, s[:])
				lee.Unlock()
				if e != nil {
					fallo.Store(e)
					return
				}
				for j := 0; j < 588; j++ {
					iz[k*588+j] = int16(binary.LittleEndian.Uint16(s[4*j:]))
					de[k*588+j] = int16(binary.LittleEndian.Uint16(s[4*j+2:]))
				}
			}
			sal[i] = adpcm(reduce(iz), reduce(de))
			avance(10 + int(atomic.AddInt64(&hecho, int64(n))*80/total))
		}()
	}
	wg.Wait()
	if e := fallo.Load(); e != nil {
		return nil, nil, nil, e.(error)
	}
	mus = make([]byte, 1024)
	for i := 1; i < len(sal); i++ {
		binary.BigEndian.PutUint32(mus[8*(i+1):], uint32(len(mus)))
		binary.BigEndian.PutUint32(mus[8*(i+1)+4:], uint32(len(sal[i])/bloqueIMA))
		mus = append(mus, sal[i]...)
	}
	return
}

// instala arma la ROM y la deja en la carpeta destino. Devuelve la ruta.
func instala(ruta, destino string, aviso func(string), avance func(int)) (string, error) {
	var f ficha
	if err := json.Unmarshal(baseJS, &f); err != nil {
		return "", err
	}
	avance(1)
	aviso(tr("Leyendo el disco: ", "Reading the disc: ") + filepath.Base(ruta))
	d, err := abreDisco(ruta)
	if err != nil {
		return "", err
	}
	defer d.cierra()
	dat, toc, mus, err := datos(d, func(x []byte) error {
		if len(x) != f.Disco.Largo || suma(x) != f.Disco.Sha {
			return errors.New(tr("los datos no son los de Daytona USA (USA) de Saturn. Puede ser la versión japonesa o europea, la Championship Circuit Edition, o una copia dañada", "the data does not match Daytona USA (USA) for Saturn. It may be the Japanese or European version, the Championship Circuit Edition, or a damaged copy"))
		}
		aviso(tr("Disco correcto: Daytona USA (USA).", "Correct disc: Daytona USA (USA)."))
		return nil
	}, aviso, avance)
	if err != nil {
		return "", err
	}
	if len(mus) != f.Musica.Largo || suma(toc) != f.Toc.Sha {
		return "", errors.New(tr("las canciones no duran lo mismo que en el disco original: la copia no es completa. Vuelve a sacar la imagen de tu disco", "the songs do not have the same length as on the original disc: the copy is not complete. Make the image of your disc again"))
	}
	aviso(tr("Armando la ROM...", "Building the ROM..."))
	z, err := gzip.NewReader(bytes.NewReader(baseGz))
	if err != nil {
		return "", err
	}
	rom, err := io.ReadAll(z)
	if err != nil || len(rom) != f.Rom {
		return "", errors.New(tr("el instalador está dañado: vuelve a descargarlo", "the installer is damaged: download it again"))
	}
	copy(rom[f.Disco.Pos:], dat)
	copy(rom[f.Toc.Pos:], toc)
	copy(rom[f.Musica.Pos:], mus)
	avance(93)
	if err := os.MkdirAll(destino, 0o755); err != nil {
		return "", fmt.Errorf(tr("no puedo crear la carpeta de destino: %v", "cannot create the destination folder: %v"), err)
	}
	fin := filepath.Join(destino, nombreROM)
	tmp := fin + ".tmp"
	if err := os.WriteFile(tmp, rom, 0o644); err != nil {
		os.Remove(tmp)
		return "", fmt.Errorf(tr("no puedo escribir la ROM (¿disco lleno o protegido? hacen falta 62 MB): %v", "cannot write the ROM (disk full or write-protected? 62 MB are needed): %v"), err)
	}
	avance(97)
	leida, err := os.ReadFile(tmp)
	if err != nil || !bytes.Equal(leida, rom) {
		os.Remove(tmp)
		return "", errors.New(tr("la ROM no quedó bien escrita: revisa la tarjeta SD o el disco", "the ROM was not written correctly: check the SD card or the disk"))
	}
	os.Remove(fin)
	if err := os.Rename(tmp, fin); err != nil {
		os.Remove(tmp)
		return "", fmt.Errorf(tr("no puedo reemplazar la ROM anterior (¿la tienes abierta en un emulador?): %v", "cannot replace the previous ROM (is it open in an emulator?): %v"), err)
	}
	if suma(rom) == f.Sha {
		aviso(tr("Comprobada: la ROM es idéntica a la original de Hornetona 64 "+version+".", "Verified: the ROM is identical to the original Hornetona 64 "+version+"."))
	} else {
		aviso(tr("ROM lista. (La música de tu copia tiene pequeñas diferencias con la de referencia; el juego funciona igual.)", "ROM ready. (The music in your copy has small differences from the reference one; the game works the same.)"))
	}
	avance(100)
	return fin, nil
}
