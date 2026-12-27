//go:build !gui

package main

// Sin ventana. Para jugar:       instalador disco.chd carpeta
// Para compilar desde el codigo: instalador datos disco.chd carpeta    (deja disco.bin, toc.bin y music.bin)
//                                instalador base rom.z64 carpeta       (crea base.bin y base.json a partir de la ROM completa)

import (
	"bytes"
	"compress/gzip"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
)

func main() {
	a := os.Args[1:]
	fallo := func(err error) {
		if err != nil {
			fmt.Fprintln(os.Stderr, "ERROR:", err)
			os.Exit(1)
		}
	}
	di := func(s string) { fmt.Println(s) }
	switch {
	case len(a) == 2 && a[0] == "ayuda": // el texto de LEEME.txt (es) y README.txt (en)
		idioma = a[1]
		fmt.Print(tr(ayudaEs, ayudaEn))
	case len(a) == 3 && a[0] == "datos":
		d, err := abreDisco(a[1])
		fallo(err)
		dat, toc, mus, err := datos(d, nil, di, func(int) {})
		fallo(err)
		for n, x := range map[string][]byte{"disco.bin": dat, "toc.bin": toc, "music.bin": mus} {
			fallo(os.WriteFile(filepath.Join(a[2], n), x, 0o644))
		}
	case len(a) == 3 && a[0] == "base":
		rom, err := os.ReadFile(a[1])
		fallo(err)
		f := ficha{Rom: len(rom), Sha: suma(rom)}
		for n, h := range map[string]*hueco{"disco.bin": &f.Disco, "toc.bin": &f.Toc, "music.bin": &f.Musica} {
			x, err := os.ReadFile(filepath.Join(a[2], n))
			fallo(err)
			h.Pos, h.Largo, h.Sha = bytes.Index(rom, x), len(x), suma(x)
			if h.Pos < 0 || bytes.Contains(rom[h.Pos+1:], x) {
				fallo(fmt.Errorf("%s no esta en la ROM una sola vez", n))
			}
		}
		for _, h := range []hueco{f.Disco, f.Toc, f.Musica} {
			clear(rom[h.Pos : h.Pos+h.Largo])
		}
		var b bytes.Buffer
		z, _ := gzip.NewWriterLevel(&b, 9)
		z.Write(rom)
		z.Close()
		j, _ := json.MarshalIndent(f, "", " ")
		fallo(os.WriteFile("base.bin", b.Bytes(), 0o644))
		fallo(os.WriteFile("base.json", j, 0o644))
		fmt.Println("base.bin:", b.Len(), "octetos")
	case len(a) == 2:
		r, err := instala(a[0], a[1], di, func(int) {})
		fallo(err)
		fmt.Println(r)
	default:
		fmt.Println("instalador disco.chd carpeta")
	}
}
