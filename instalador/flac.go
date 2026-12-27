package main

// Decodificador minimo de FLAC: tramas sin cabecera de archivo, 2 canales de 16 bits, como las guarda el formato CHD.
// Traducido de tools/flac.py de Hornet (GPLv3).

import (
	"errors"
	"math/bits"
)

var errFlac = errors.New("audio FLAC dañado")

type lector struct {
	d []byte
	p int // en bits
}

func (b *lector) lee(n int) uint32 {
	v := uint64(0)
	i := b.p >> 3
	for k := 0; k < 5; k++ {
		v <<= 8
		if i+k < len(b.d) {
			v |= uint64(b.d[i+k])
		}
	}
	v = v << (24 + uint(b.p&7)) >> (64 - uint(n))
	b.p += n
	if n == 0 {
		return 0
	}
	return uint32(v)
}
func (b *lector) signo(n int) int32 {
	if n == 0 {
		return 0
	}
	return int32(b.lee(n)<<(32-uint(n))) >> (32 - uint(n))
}
func (b *lector) unario() (int, error) {
	n := 0
	for {
		if b.p>>3 >= len(b.d) {
			return 0, errFlac
		}
		x := b.d[b.p>>3] << uint(b.p&7)
		if x != 0 {
			z := bits.LeadingZeros8(x)
			b.p += z + 1
			return n + z, nil
		}
		k := 8 - b.p&7
		n += k
		b.p += k
	}
}

func (b *lector) residuo(out []int32, orden int) error {
	m := b.lee(2)
	if m > 1 {
		return errFlac
	}
	pb, esc := 4, uint32(15)
	if m == 1 {
		pb, esc = 5, 31
	}
	po := b.lee(4)
	i := orden
	for q := 0; q < 1<<po; q++ {
		n := len(out) >> po
		if q == 0 {
			n -= orden
		}
		if n < 0 || i+n > len(out) {
			return errFlac
		}
		k := b.lee(pb)
		if k == esc {
			nb := int(b.lee(5))
			for ; n > 0; n-- {
				out[i] = b.signo(nb)
				i++
			}
			continue
		}
		for ; n > 0; n-- {
			u, err := b.unario()
			if err != nil {
				return err
			}
			v := uint32(u)<<k | b.lee(int(k))
			out[i] = int32(v>>1) ^ -int32(v&1)
			i++
		}
	}
	return nil
}

func (b *lector) sub(out []int32, bps int) error {
	if b.lee(1) != 0 {
		return errFlac
	}
	t := int(b.lee(6))
	w := 0
	if b.lee(1) != 0 {
		u, err := b.unario()
		if err != nil {
			return err
		}
		w = u + 1
		bps -= w
	}
	n := len(out)
	switch {
	case t == 0:
		v := b.signo(bps)
		for i := range out {
			out[i] = v
		}
	case t == 1:
		for i := range out {
			out[i] = b.signo(bps)
		}
	case t >= 8 && t <= 12:
		o := t - 8
		if o > n {
			return errFlac
		}
		for i := 0; i < o; i++ {
			out[i] = b.signo(bps)
		}
		if err := b.residuo(out, o); err != nil {
			return err
		}
		for i := o; i < n; i++ {
			switch o {
			case 1:
				out[i] += out[i-1]
			case 2:
				out[i] += 2*out[i-1] - out[i-2]
			case 3:
				out[i] += 3*out[i-1] - 3*out[i-2] + out[i-3]
			case 4:
				out[i] += 4*out[i-1] - 6*out[i-2] + 4*out[i-3] - out[i-4]
			}
		}
	case t >= 32:
		o := t - 31
		if o > n {
			return errFlac
		}
		for i := 0; i < o; i++ {
			out[i] = b.signo(bps)
		}
		pr := int(b.lee(4)) + 1
		sh := b.signo(5)
		if pr == 16 || sh < 0 {
			return errFlac
		}
		var c [32]int64
		for i := 0; i < o; i++ {
			c[i] = int64(b.signo(pr))
		}
		if err := b.residuo(out, o); err != nil {
			return err
		}
		for i := o; i < n; i++ {
			s := int64(0)
			for k := 0; k < o; k++ {
				s += c[k] * int64(out[i-1-k])
			}
			out[i] += int32(s >> uint(sh))
		}
	default:
		return errFlac
	}
	if w > 0 {
		for i := range out {
			out[i] <<= uint(w)
		}
	}
	return nil
}

// flacEstereo deja en dst (n muestras de 4 octetos, en orden de CD: el bajo primero) lo decodificado y devuelve los octetos leidos.
func flacEstereo(src, dst []byte) (int, error) {
	b := &lector{d: src}
	n := len(dst) / 4
	var l, r [65536]int32
	for h := 0; h < n; {
		if b.p>>3 >= len(src) || b.lee(14) != 0x3FFE {
			return 0, errFlac
		}
		b.lee(2)
		bs, sr, ch, ss := b.lee(4), b.lee(4), b.lee(4), b.lee(3)
		b.lee(1)
		x := b.lee(8)
		for e := bits.LeadingZeros8(^uint8(x)); e > 1; e-- {
			b.lee(8)
		}
		k := 0
		switch {
		case bs == 1:
			k = 192
		case bs >= 2 && bs <= 5:
			k = 576 << (bs - 2)
		case bs == 6:
			k = int(b.lee(8)) + 1
		case bs == 7:
			k = int(b.lee(16)) + 1
		case bs >= 8:
			k = 256 << (bs - 8)
		default:
			return 0, errFlac
		}
		if sr == 12 {
			b.lee(8)
		} else if sr == 13 || sr == 14 {
			b.lee(16)
		}
		b.lee(8)
		if (ss != 0 && ss != 4) || k > len(l) {
			return 0, errFlac
		}
		bl, br := 16, 16
		switch ch {
		case 1:
		case 8, 10:
			br = 17
		case 9:
			bl = 17
		default:
			return 0, errFlac
		}
		if err := b.sub(l[:k], bl); err != nil {
			return 0, err
		}
		if err := b.sub(r[:k], br); err != nil {
			return 0, err
		}
		b.p = (b.p+7)&^7 + 16
		for i := 0; i < k && h < n; i++ {
			a, c := l[i], r[i]
			switch ch {
			case 8:
				c = a - c
			case 9:
				a += c
			case 10:
				m := a<<1 | c&1
				a, c = (m+c)>>1, (m-c)>>1
			}
			dst[4*h], dst[4*h+1], dst[4*h+2], dst[4*h+3] = byte(a), byte(a>>8), byte(c), byte(c>>8)
			h++
		}
	}
	return b.p >> 3, nil
}
