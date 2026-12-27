package main

// La musica del disco (44100 Hz, 16 bits) pasa a 22050 Hz en IMA ADPCM estereo, en bloques de 512 octetos (505 muestras).
// Todo con numeros enteros: sale lo mismo, octeto a octeto, en cualquier PC.

import "math"

const (
	bloqueIMA  = 512
	muestraIMA = 505
	haz        = 12 // caminos que se siguen a la vez al comprimir
	mitad      = 63 // el filtro tiene 2*mitad+1 puntos
)

var paso = [89]int32{7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767}
var salto = [8]int{-1, -1, -1, -1, 2, 4, 6, 8}

// Filtro de media banda con ventana de Kaiser, en 1/2^20.
var filtro = func() (c [mitad + 1]int64) {
	bes := func(x float64) float64 {
		s, t := 1.0, 1.0
		for k := 1; k < 40; k++ {
			t *= x / 2 / float64(k)
			s += t * t
		}
		return s
	}
	const corte, beta = 0.235, 8.0 // corte: en ciclos por muestra de 44100 (10,36 kHz)
	var f [mitad + 1]float64
	suma := 0.0
	for i := range f {
		x := float64(i)
		v := 2 * corte
		if i > 0 {
			v = math.Sin(2*math.Pi*corte*x) / (math.Pi * x)
		}
		f[i] = v * bes(beta*math.Sqrt(1-x*x/float64((mitad+1)*(mitad+1)))) / bes(beta)
		suma += f[i]
		if i > 0 {
			suma += f[i]
		}
	}
	for i := range f {
		c[i] = int64(math.Round(f[i] / suma * (1 << 20)))
	}
	return
}()

// reduce filtra un canal y se queda con una de cada dos muestras.
func reduce(s []int16) []int16 {
	o := make([]int16, len(s)/2)
	v := func(i int) int64 {
		if i < 0 || i >= len(s) {
			return 0
		}
		return int64(s[i])
	}
	for k := range o {
		i := 2 * k
		a := filtro[0] * v(i)
		if i >= mitad && i+mitad < len(s) {
			for j := 1; j <= mitad; j++ {
				a += filtro[j] * (int64(s[i-j]) + int64(s[i+j]))
			}
		} else {
			for j := 1; j <= mitad; j++ {
				a += filtro[j] * (v(i-j) + v(i+j))
			}
		}
		a = (a + 1<<19) >> 20
		if a > 32767 {
			a = 32767
		} else if a < -32768 {
			a = -32768
		}
		o[k] = int16(a)
	}
	return o
}

type camino struct {
	p, k int32 // prediccion e indice de paso
	e    int64 // error acumulado
	de   int8  // camino del que viene
	n    uint8 // codigo
}

// comprime un canal de un bloque: elige los codigos siguiendo a la vez los `haz` mejores caminos. Devuelve el indice final.
func comprime(s []int16, k0 int32, cod *[muestraIMA]uint8) int32 {
	var h [muestraIMA][haz]camino
	n := 1
	h[0][0] = camino{p: int32(s[0]), k: k0}
	for i := 1; i < muestraIMA; i++ {
		obj := int32(s[i])
		var sg [haz]camino
		m := 0
		for a := 0; a < n; a++ {
			c := &h[i-1][a]
			st := paso[c.k]
			d := obj - c.p
			sn := uint8(0)
			if d < 0 {
				d, sn = -d, 8
			}
			q := d * 4 / st // el codigo cuyo escalon contiene la diferencia
			for _, x := range [3]int32{q, q - 1, q + 1} {
				if x < 0 || x > 7 {
					if x != q {
						continue
					}
					x = 7
				}
				y := st * (2*x + 1) >> 3
				if sn != 0 {
					y = -y
				}
				p := c.p + y
				if p > 32767 {
					p = 32767
				} else if p < -32768 {
					p = -32768
				}
				g := int64(obj - p)
				e := c.e + g*g
				if m == haz && e >= sg[m-1].e {
					continue
				}
				k := c.k + int32(salto[x])
				if k < 0 {
					k = 0
				} else if k > 88 {
					k = 88
				}
				// dos caminos en el mismo punto: solo sigue el mejor
				z, fuera := m, false
				for j := 0; j < m; j++ {
					if sg[j].p == p && sg[j].k == k {
						if sg[j].e <= e {
							fuera = true
						} else {
							z = j
						}
						break
					}
				}
				if fuera {
					continue
				}
				if z == m {
					if m < haz {
						m++
					} else {
						z = m - 1
					}
				}
				for z > 0 && sg[z-1].e > e {
					sg[z] = sg[z-1]
					z--
				}
				sg[z] = camino{p: p, k: k, e: e, de: int8(a), n: uint8(x) | sn}
			}
		}
		h[i] = sg
		n = m
	}
	fin := h[muestraIMA-1][0].k
	a := int8(0)
	for i := muestraIMA - 1; i > 0; i-- {
		cod[i] = h[i][a].n
		a = h[i][a].de
	}
	return fin
}

// adpcm comprime una cancion entera; los dos canales llegan ya a 22050 Hz. El ultimo bloque se completa repitiendo la muestra final.
func adpcm(iz, de []int16) []byte {
	n := (len(iz) + muestraIMA - 1) / muestraIMA
	for len(iz) < n*muestraIMA {
		iz, de = append(iz, iz[len(iz)-1]), append(de, de[len(de)-1])
	}
	o := make([]byte, n*bloqueIMA)
	k := [2]int32{}
	for b := 0; b < n; b++ {
		q := o[b*bloqueIMA : (b+1)*bloqueIMA]
		for c, s := range [2][]int16{iz, de} {
			s = s[b*muestraIMA : (b+1)*muestraIMA]
			var cod [muestraIMA]uint8
			q[4*c], q[4*c+1], q[4*c+2] = byte(s[0]), byte(uint16(s[0])>>8), byte(k[c])
			k[c] = comprime(s, k[c], &cod)
			for i := 1; i < muestraIMA; i++ {
				j := i - 1
				q[8+j/8*8+4*c+j%8/2] |= cod[i] << uint(4*(j&1))
			}
		}
	}
	return o
}
