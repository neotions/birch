// dcreports is independent of the campaign and Discord. It accepts only the
// small diagnostic vocabulary shown to the player by the Windows client.
package main

import (
	"crypto/rand"
	"crypto/sha256"
	"crypto/tls"
	"encoding/hex"
	"flag"
	"io"
	"log"
	"net/http"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"time"
)

const places = "brook|fishery|flutes|cathedral|whalefall|swallow|hanging-wood|tarn|upfall|loading|none"
const targets = "ned|shelf|chute|hammer|station|other|none"
const events = "start|load-game|exception|connection-ended|save-failed|interact|tick-complete|sent|not-sent|accepted|rejected|gpu-budget|cpu-budget|frame-budget|gpu-error|asset-error|out-of-memory|range-error|" + places + "|" + targets

var schema = regexp.MustCompile(`^product=dangerous-cavern
(?:version=0\.4\.(?:2\.1|3)
birch=0\.6\.4\.1
packs=brook11-knockwater5|version=0\.4\.[45]
birch=0\.6\.5
packs=brook12-knockwater6|version=0\.4\.5\.1
birch=0\.6\.5\.1
packs=brook12-knockwater6|version=0\.4\.6
birch=0\.6\.6
packs=brook13-knockwater6|version=0\.4\.6\.[123]
birch=0\.6\.6
packs=brook14-knockwater6|version=0\.4\.7
birch=0\.6\.7
packs=brook14-knockwater6|version=0\.4\.8(?:\.1)?
birch=0\.6\.8
packs=brook14-knockwater6|version=0\.(?:4\.9|5\.0)
birch=0\.7\.0
packs=brook14-knockwater6|version=0\.5\.0
birch=0\.7\.0
packs=brook15-knockwater6|version=0\.5\.1
birch=0\.7\.1
packs=brook16-knockwater6|version=0\.22\.0
birch=0\.8\.0
packs=brook16-knockwater6)
utc=([0-9TZ:-]{20})
build=([0-9a-f]{1,8})
exit=([0-9a-f]{1,8})
exception=([0-9a-f]{1,8})
module=(client|unknown)
offset=([0-9a-f]{1,16})
mode=(solo|multiplayer|none)
room=(` + places + `)
focus=(` + targets + `)
events=(?:` + events + `)(?:,(?:` + events + `)){0,9}
$`)

type collector struct {
	dir    string
	mu     sync.Mutex
	count  int
	minute int64
	rate   int
}

func (c *collector) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	if r.Method != "POST" || r.RequestURI != "/v1/reports" || r.Header.Get("Content-Type") != "text/plain" {
		w.WriteHeader(http.StatusBadRequest)
		return
	}
	b, err := io.ReadAll(http.MaxBytesReader(w, r.Body, 1024))
	if err != nil {
		w.WriteHeader(http.StatusRequestEntityTooLarge)
		return
	}
	fields := schema.FindStringSubmatch(string(b))
	if fields == nil {
		w.WriteHeader(http.StatusBadRequest)
		return
	}
	if _, err := time.Parse(time.RFC3339, fields[1]); err != nil {
		w.WriteHeader(http.StatusBadRequest)
		return
	}
	c.mu.Lock()
	defer c.mu.Unlock()
	if now := time.Now().Unix() / 60; now != c.minute {
		c.rate = 0
		c.minute = now
	}
	if c.rate >= 60 || c.count >= 4096 {
		w.WriteHeader(http.StatusTooManyRequests)
		return
	}
	c.rate++
	// The group is stable across reports of a given build and fault site.
	group := sha256.Sum256([]byte(strings.Join(fields[2:7], "/")))
	var nonce [6]byte
	rand.Read(nonce[:])
	id := hex.EncodeToString(group[:6]) + hex.EncodeToString(nonce[:])
	f, err := os.OpenFile(filepath.Join(c.dir, id+".txt"), os.O_CREATE|os.O_WRONLY|os.O_EXCL, 0600)
	if err != nil {
		w.WriteHeader(http.StatusServiceUnavailable)
		return
	}
	c.count++
	_, err = f.Write(b)
	if closeErr := f.Close(); err != nil || closeErr != nil {
		w.WriteHeader(http.StatusServiceUnavailable)
		return
	}
	w.Header().Set("Content-Type", "text/plain")
	w.WriteHeader(http.StatusCreated)
	io.WriteString(w, id)
}

func main() {
	addr := flag.String("listen", "127.0.0.1:8443", "TLS listen address")
	dir := flag.String("dir", "", "private reports directory")
	cert := flag.String("cert", "", "TLS certificate chain")
	key := flag.String("key", "", "TLS key")
	flag.Parse()
	if *dir == "" || *cert == "" || *key == "" {
		log.Fatal("Set -dir, -cert and -key")
	}
	if err := os.MkdirAll(*dir, 0700); err != nil {
		log.Fatal(err)
	}
	files, err := os.ReadDir(*dir)
	if err != nil {
		log.Fatal(err)
	}
	s := &http.Server{Addr: *addr, Handler: &collector{dir: *dir, count: len(files)}, ReadTimeout: 5 * time.Second,
		WriteTimeout: 5 * time.Second, IdleTimeout: 10 * time.Second, MaxHeaderBytes: 4096,
		TLSConfig: &tls.Config{MinVersion: tls.VersionTLS12}}
	log.Fatal(s.ListenAndServeTLS(*cert, *key))
}
