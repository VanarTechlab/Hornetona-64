package main

// Lector de imagenes de CD en formato CHD v5 (MAME). Traducido de tools/chd.py de Hornet (GPLv3).

import (
	"bytes"
	"compress/flate"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"os"
	"strconv"
	"strings"

	"github.com/klauspost/compress/zstd"
	"github.com/ulikunitz/xz/lzma"
)

const tramaCHD = 2448 // 2352 del sector + 96 de subcodigo

type entradaCHD struct {
	tipo  int
	largo int
	pos   int64
	crc   uint16
}
type pistaCHD struct {
	audio               bool
	tramas, pre, inicio int
	datos               int // octetos utiles por trama: 2352 (cruda) o 2048
}
type chd struct {
	f      *os.File
	comp   [4]string
	hunk   int
	mapa   []entradaCHD
	pistas []pistaCHD
	zst    *zstd.Decoder
}

func crc16(d []byte, c uint16) uint16 {
	for _, b := range d {
		c ^= uint16(b) << 8
		for i := 0; i < 8; i++ {
			if c&0x8000 != 0 {
				c = c<<1 ^ 0x1021
			} else {
				c <<= 1
			}
		}
	}
	return c
}

func abreCHD(ruta string) (*chd, error) {
	f, err := os.Open(ruta)
	if err != nil {
		return nil, err
	}
	c := &chd{f: f}
	if err := c.cabecera(); err != nil {
		f.Close()
		return nil, err
	}
	return c, nil
}

func (c *chd) cabecera() error {
	h := make([]byte, 124)
	if _, err := io.ReadFull(c.f, h); err != nil || string(h[:8]) != "MComprHD" {
		return errors.New(tr("el archivo no es un CHD válido", "the file is not a valid CHD"))
	}
	be := binary.BigEndian
	if v := be.Uint32(h[12:]); v != 5 {
		return fmt.Errorf(tr("el CHD es de la versión %d y hace falta la 5: vuelve a crearlo con un chdman actual", "this is a version %d CHD and version 5 is needed: create it again with a current chdman"), v)
	}
	for i := range c.comp {
		c.comp[i] = string(h[16+4*i : 20+4*i])
	}
	logico, mapa, meta := be.Uint64(h[32:]), int64(be.Uint64(h[40:])), int64(be.Uint64(h[48:]))
	c.hunk = int(be.Uint32(h[56:]))
	if c.hunk == 0 || c.hunk%tramaCHD != 0 || c.hunk > 1<<24 || logico > 1<<31 {
		return errors.New(tr("el CHD no es de un CD", "this CHD is not a CD image"))
	}
	if !bytes.Equal(h[104:124], make([]byte, 20)) {
		return errors.New(tr("el CHD depende de otro CHD", "this CHD depends on another CHD"))
	}
	ini := 0
	for meta != 0 {
		var m [16]byte
		if _, err := c.f.ReadAt(m[:], meta); err != nil {
			return err
		}
		n := int(be.Uint32(m[4:]) & 0xffffff)
		d := make([]byte, n)
		if _, err := c.f.ReadAt(d, meta+16); err != nil {
			return err
		}
		meta = int64(be.Uint64(m[8:]))
		if t := string(m[:4]); t != "CHT2" && t != "CHTR" {
			continue
		}
		p := pistaCHD{inicio: ini, datos: 2352}
		pg := ""
		for _, kv := range strings.Fields(strings.TrimRight(string(d), "\x00")) {
			k, v, _ := strings.Cut(kv, ":")
			switch k {
			case "TYPE":
				p.audio = v == "AUDIO"
				if v == "MODE1" {
					p.datos = 2048
				}
			case "FRAMES":
				p.tramas, _ = strconv.Atoi(v)
			case "PREGAP":
				p.pre, _ = strconv.Atoi(v)
			case "PGTYPE":
				pg = v
			}
		}
		if !strings.HasPrefix(pg, "V") { // la pausa no esta guardada en el archivo
			p.pre = -p.pre
		}
		c.pistas = append(c.pistas, p)
		ini += (p.tramas + 3) / 4 * 4
	}
	if len(c.pistas) == 0 {
		return errors.New(tr("el CHD no es de un CD", "this CHD is not a CD image"))
	}
	return c.leeMapa(mapa, int((logico+uint64(c.hunk)-1)/uint64(c.hunk)))
}

func (c *chd) leeMapa(pos int64, n int) error {
	mal := errors.New(tr("el CHD está dañado (índice)", "the CHD is damaged (index)"))
	if c.comp[0] == "\x00\x00\x00\x00" { // sin comprimir
		m := make([]byte, 4*n)
		if _, err := c.f.ReadAt(m, pos); err != nil {
			return mal
		}
		for i := 0; i < n; i++ {
			c.mapa = append(c.mapa, entradaCHD{tipo: 14, largo: c.hunk, pos: int64(binary.BigEndian.Uint32(m[4*i:])) * int64(c.hunk)})
		}
		return nil
	}
	var h [16]byte
	if _, err := c.f.ReadAt(h[:], pos); err != nil {
		return mal
	}
	d := make([]byte, binary.BigEndian.Uint32(h[:]))
	if len(d) > 1<<26 {
		return mal
	}
	if _, err := c.f.ReadAt(d, pos+16); err != nil {
		return mal
	}
	cur := int64(binary.BigEndian.Uint64(h[2:]) & 0xffffffffffff)
	lb, sb, pb := int(h[12]), int(h[13]), int(h[14])
	b := &lector{d: d}
	// arbol de Huffman de 16 simbolos y 8 bits como mucho
	var largo []int
	for len(largo) < 16 {
		v := int(b.lee(4))
		if v != 1 {
			largo = append(largo, v)
			continue
		}
		if v = int(b.lee(4)); v == 1 {
			largo = append(largo, 1)
			continue
		}
		for k := int(b.lee(4)) + 3; k > 0; k-- {
			largo = append(largo, v)
		}
	}
	if len(largo) != 16 {
		return mal
	}
	var hist [33]int
	for _, l := range largo {
		hist[l]++
	}
	a := 0
	for l := 32; l > 0; l-- {
		s := (a + hist[l]) >> 1
		hist[l] = a
		a = s
	}
	var tabla [256][2]int
	for s, l := range largo {
		if l == 0 {
			continue
		}
		k := hist[l]
		hist[l]++
		for i := k << (8 - l); i < (k+1)<<(8-l) && i < 256; i++ {
			tabla[i] = [2]int{s, l}
		}
	}
	simbolo := func() int {
		q := b.p
		e := tabla[b.lee(8)]
		b.p = q + e[1]
		return e[0]
	}
	tipos := make([]int, 0, n)
	ult, rep := 0, 0
	for len(tipos) < n {
		if rep > 0 {
			rep--
			tipos = append(tipos, ult)
			continue
		}
		switch v := simbolo(); v {
		case 7:
			tipos = append(tipos, ult)
			rep = 2 + simbolo()
		case 8:
			tipos = append(tipos, ult)
			rep = 18 + simbolo()<<4
			rep += simbolo()
		default:
			tipos = append(tipos, v)
			ult = v
		}
	}
	crudo := make([]byte, 0, 12*n)
	self, padre := int64(0), int64(0)
	ancho := func(k int) int64 {
		if k > 32 {
			x := int64(b.lee(k - 32))
			return x<<32 | int64(b.lee(32))
		}
		return int64(b.lee(k))
	}
	for i, t := range tipos {
		e := entradaCHD{tipo: t, pos: cur}
		switch t {
		case 0, 1, 2, 3:
			e.largo = int(b.lee(lb))
			cur += int64(e.largo)
			e.crc = uint16(b.lee(16))
		case 4:
			e.largo = c.hunk
			cur += int64(e.largo)
			e.crc = uint16(b.lee(16))
		case 5:
			self = ancho(sb)
			e.pos = self
		case 6:
			padre = ancho(pb)
			e.pos = padre
		case 9, 10:
			self += int64(t - 9)
			e.tipo, e.pos = 5, self
		default:
			return mal
		}
		if e.tipo == 5 && e.pos >= int64(i) {
			return mal
		}
		c.mapa = append(c.mapa, e)
		var r [12]byte
		r[0] = byte(e.tipo)
		r[1], r[2], r[3] = byte(e.largo>>16), byte(e.largo>>8), byte(e.largo)
		for k := 0; k < 6; k++ {
			r[4+k] = byte(e.pos >> uint(40-8*k))
		}
		r[10], r[11] = byte(e.crc>>8), byte(e.crc)
		crudo = append(crudo, r[:]...)
	}
	if crc16(crudo, 0xffff) != binary.BigEndian.Uint16(h[10:]) {
		return mal
	}
	return nil
}

func infla(d []byte, n int) ([]byte, error) {
	o := make([]byte, n)
	_, err := io.ReadFull(flate.NewReader(bytes.NewReader(d)), o)
	return o, err
}

// bloque devuelve los sectores del bloque n (2352 octetos por trama, sin subcodigo; el audio, en orden de CD).
// En los sectores de datos no se rehacen la sincronia ni la correccion de errores: aqui no hacen falta.
func (c *chd) bloque(n int) ([]byte, error) {
	if n < 0 || n >= len(c.mapa) {
		return nil, errors.New(tr("el CHD está incompleto", "the CHD is incomplete"))
	}
	e := c.mapa[n]
	if e.tipo == 5 {
		return c.bloque(int(e.pos))
	}
	mal := fmt.Errorf(tr("el CHD está dañado (bloque %d)", "the CHD is damaged (block %d)"), n)
	src := make([]byte, e.largo)
	if _, err := c.f.ReadAt(src, e.pos); err != nil {
		return nil, mal
	}
	k := c.hunk / tramaCHD
	if e.tipo == 4 || e.tipo == 14 {
		if e.tipo == 4 && crc16(src, 0xffff) != e.crc {
			return nil, mal
		}
		o := make([]byte, k*2352)
		for i := 0; i < k; i++ {
			copy(o[i*2352:(i+1)*2352], src[i*tramaCHD:])
		}
		return c.gira(o, n), nil
	}
	if e.tipo > 3 {
		return nil, mal
	}
	cod := c.comp[e.tipo]
	if cod == "cdfl" {
		o := make([]byte, k*2352)
		if _, err := flacEstereo(src, o); err != nil {
			return nil, mal
		}
		return o, nil
	}
	ecc, lb := (k+7)/8, 2
	if c.hunk >= 65536 {
		lb = 3
	}
	if len(src) < ecc+lb {
		return nil, mal
	}
	base := 0
	for _, x := range src[ecc : ecc+lb] {
		base = base<<8 | int(x)
	}
	if ecc+lb+base > len(src) {
		return nil, mal
	}
	src = src[ecc+lb : ecc+lb+base]
	var o []byte
	var err error
	switch cod {
	case "cdzl":
		o, err = infla(src, k*2352)
	case "cdlz":
		cab := make([]byte, 13)
		cab[0] = 0x5d
		binary.LittleEndian.PutUint32(cab[1:], 1<<26)
		binary.LittleEndian.PutUint64(cab[5:], uint64(k*2352))
		var r *lzma.Reader
		if r, err = lzma.NewReader(io.MultiReader(bytes.NewReader(cab), bytes.NewReader(src))); err == nil {
			o = make([]byte, k*2352)
			_, err = io.ReadFull(r, o)
		}
	case "cdzs":
		if c.zst == nil {
			c.zst, _ = zstd.NewReader(nil)
		}
		o, err = c.zst.DecodeAll(src, nil)
	default:
		err = errors.New(cod)
	}
	if err != nil || len(o) != k*2352 {
		return nil, mal
	}
	return c.gira(o, n), nil
}

// gira pone el audio en orden de CD (el CHD lo guarda al reves, salvo en FLAC, que ya se escribe bien).
func (c *chd) gira(o []byte, n int) []byte {
	k := c.hunk / tramaCHD
	for i := 0; i < k; i++ {
		t := n*k + i
		for _, p := range c.pistas {
			if p.audio && t >= p.inicio && t < p.inicio+p.tramas {
				s := o[i*2352 : (i+1)*2352]
				for j := 0; j+1 < len(s); j += 2 {
					s[j], s[j+1] = s[j+1], s[j]
				}
			}
		}
	}
	return o
}
