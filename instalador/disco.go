package main

// Lectura del disco de Saturn: .chd, o .cue con su .bin (uno solo o uno por pista).

import (
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

type pista struct {
	audio  bool
	ini    int                         // sector donde empieza la musica (INDEX 01), contado desde el principio del disco
	fin    int                         // sector donde acaba (uno mas alla)
	sector func(k int, o []byte) error // k: 0 a fin-ini-1; o: 2352 octetos (o 2048 utiles en la de datos)
}
type disco struct {
	pistas []pista
	cierra func()
}

func abreDisco(ruta string) (*disco, error) {
	switch strings.ToLower(filepath.Ext(ruta)) {
	case ".chd":
		return discoCHD(ruta)
	case ".cue":
		return discoCue(ruta)
	case ".bin", ".img":
		base := strings.TrimSuffix(ruta, filepath.Ext(ruta))
		if c := base + ".cue"; existe(c) {
			return discoCue(c)
		}
		if i := strings.LastIndex(strings.ToLower(base), " (track"); i > 0 && existe(base[:i]+".cue") {
			return discoCue(base[:i] + ".cue")
		}
		return nil, errors.New(tr("elige el archivo .cue que va junto al .bin (sin él no se sabe dónde empieza cada canción)", "choose the .cue file that goes with the .bin (without it there is no way to know where each song starts)"))
	case ".iso":
		return nil, errors.New(tr("un .iso no lleva la música del disco: usa un .chd, o un .cue con su .bin", "an .iso does not contain the disc music: use a .chd, or a .cue with its .bin"))
	}
	return nil, errors.New(tr("ese tipo de archivo no sirve: usa un .chd, o un .cue con su .bin", "that file type is not supported: use a .chd, or a .cue with its .bin"))
}

// utiles saca los 2048 octetos de datos de un sector crudo.
func utiles(s []byte) []byte {
	if s[15] == 2 {
		return s[24 : 24+2048]
	}
	return s[16 : 16+2048]
}

func discoCHD(ruta string) (*disco, error) {
	c, err := abreCHD(ruta)
	if err != nil {
		return nil, err
	}
	d := &disco{cierra: func() { c.f.Close() }}
	k := c.hunk / tramaCHD
	pos := 0
	for _, p := range c.pistas {
		p, pre, falta := p, p.pre, 0
		if pre < 0 { // pausa que no esta en el archivo
			falta, pre = -pre, 0
		}
		cual, dat := -1, []byte(nil)
		d.pistas = append(d.pistas, pista{audio: p.audio, ini: pos + falta + pre, fin: pos + falta + p.tramas, sector: func(n int, o []byte) error {
			t := p.inicio + pre + n
			if t/k != cual {
				b, err := c.bloque(t / k)
				if err != nil {
					return err
				}
				cual, dat = t/k, b
			}
			s := dat[t%k*2352 : (t%k+1)*2352]
			if p.audio {
				copy(o, s)
			} else if p.datos == 2048 {
				copy(o, s[:2048])
			} else {
				copy(o, utiles(s))
			}
			return nil
		}})
		pos += falta + p.tramas
	}
	return d, nil
}

func msf(s string) (int, error) {
	var m, e, f int
	if n, _ := fmt.Sscanf(s, "%d:%d:%d", &m, &e, &f); n != 3 {
		return 0, errors.New(s)
	}
	return (m*60+e)*75 + f, nil
}

func discoCue(ruta string) (*disco, error) {
	txt, err := os.ReadFile(ruta)
	if err != nil {
		return nil, err
	}
	type pt struct {
		arch, tam      int
		audio          bool
		i0, i1, pregap int
	}
	var ps []pt
	var fs []*os.File
	var largo []int64
	d := &disco{cierra: func() {
		for _, f := range fs {
			f.Close()
		}
	}}
	malo := func(q string) (*disco, error) { d.cierra(); return nil, errors.New(q) }
	for n, l := range strings.Split(strings.TrimPrefix(string(txt), "\ufeff"), "\n") {
		l = strings.TrimSpace(l)
		c := strings.Fields(l)
		if len(c) == 0 {
			continue
		}
		raro := func() (*disco, error) {
			return malo(fmt.Sprintf(tr("no entiendo la línea %d del .cue: %s", "cannot read line %d of the .cue: %s"), n+1, l))
		}
		switch strings.ToUpper(c[0]) {
		case "FILE":
			x := strings.TrimSpace(l[4:])
			if strings.HasPrefix(x, `"`) && strings.LastIndex(x, `"`) > 0 {
				x = x[1:strings.LastIndex(x, `"`)]
			} else if len(c) >= 3 {
				x = strings.TrimSpace(strings.TrimSuffix(x, c[len(c)-1]))
			}
			if e := strings.ToLower(filepath.Ext(x)); e == ".wav" || e == ".mp3" || e == ".ogg" || e == ".flac" {
				return malo(fmt.Sprintf(tr("la música está en archivos %s: hace falta una copia en .bin o en .chd", "the music is in %s files: a .bin or .chd copy is needed"), e))
			}
			f, err := os.Open(filepath.Join(filepath.Dir(ruta), filepath.FromSlash(strings.ReplaceAll(x, `\`, "/"))))
			if err != nil {
				return malo(fmt.Sprintf(tr("falta el archivo \"%s\", que tiene que estar en la misma carpeta que el .cue", "the file \"%s\" is missing; it has to be in the same folder as the .cue"), x))
			}
			st, _ := f.Stat()
			fs, largo = append(fs, f), append(largo, st.Size())
		case "TRACK":
			if len(c) < 3 || len(fs) == 0 {
				return raro()
			}
			t := strings.ToUpper(c[2])
			p := pt{arch: len(fs) - 1, audio: t == "AUDIO", tam: 2352, i0: -1, i1: -1}
			if !p.audio {
				if i := strings.IndexByte(t, '/'); i > 0 {
					p.tam, _ = strconv.Atoi(t[i+1:])
				}
				if p.tam != 2352 && p.tam != 2048 {
					return raro()
				}
			}
			ps = append(ps, p)
		case "PREGAP", "INDEX":
			if len(ps) == 0 || len(c) < 2 {
				return raro()
			}
			p := &ps[len(ps)-1]
			v, err := msf(c[len(c)-1])
			if err != nil {
				return raro()
			}
			if strings.ToUpper(c[0]) == "PREGAP" {
				p.pregap = v
			} else if c[1] == "00" || c[1] == "0" {
				p.i0 = v
			} else if c[1] == "01" || c[1] == "1" {
				p.i1 = v
			}
		}
	}
	if len(ps) == 0 {
		return malo(tr("el .cue no tiene pistas", "the .cue has no tracks"))
	}
	pos := 0
	base := int64(0) // octeto del archivo donde empieza la pista
	for i, p := range ps {
		if p.i1 < 0 {
			return malo(tr("al .cue le falta el INDEX 01 de una pista", "a track in the .cue has no INDEX 01"))
		}
		a := p.i1 // primer sector de la pista dentro del archivo
		if p.i0 >= 0 {
			a = p.i0
		}
		if i > 0 && ps[i-1].arch != p.arch {
			base = 0
		} else if i == 0 {
			base = int64(a) * int64(p.tam)
		}
		fin := int((largo[p.arch] - base) / int64(p.tam)) // sectores hasta el final del archivo
		if i+1 < len(ps) && ps[i+1].arch == p.arch {
			q := ps[i+1]
			b := q.i1
			if q.i0 >= 0 {
				b = q.i0
			}
			fin = b - a
		}
		if fin <= p.i1-a {
			return malo(tr("el .bin está incompleto o no corresponde a este .cue", "the .bin is incomplete or does not match this .cue"))
		}
		p, f, ini := p, fs[p.arch], base+int64(p.i1-a)*int64(p.tam)
		d.pistas = append(d.pistas, pista{audio: p.audio, ini: pos + p.pregap + p.i1 - a, fin: pos + p.pregap + fin, sector: func(n int, o []byte) error {
			var s [2352]byte
			if _, err := f.ReadAt(s[:p.tam], ini+int64(n)*int64(p.tam)); err != nil && err != io.EOF {
				return err
			}
			if p.audio || p.tam == 2048 {
				copy(o, s[:p.tam])
			} else {
				copy(o, utiles(s[:]))
			}
			return nil
		}})
		pos += p.pregap + fin
		base += int64(fin) * int64(p.tam)
	}
	return d, nil
}
