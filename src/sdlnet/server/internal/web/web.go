// Package web serves the embedded site and the JSON/WebRTC API over HTTP.
package web

import (
	"bufio"
	"bytes"
	"context"
	"crypto/sha256"
	"embed"
	"encoding/json"
	"fmt"
	"io"
	"io/fs"
	"log/slog"
	"mime"
	"net/http"
	"net/netip"
	"os"
	"path"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/pion/webrtc/v4"

	"slicksnet/internal/authority"
	"slicksnet/internal/proto"
)

//go:embed all:embed
var embedded embed.FS

func init() {
	_ = mime.AddExtensionType(".wasm", "application/wasm")
	_ = mime.AddExtensionType(".webp", "image/webp")
	_ = mime.AddExtensionType(".data", "application/octet-stream")
	_ = mime.AddExtensionType(".js", "text/javascript; charset=utf-8")
	_ = mime.AddExtensionType(".html", "text/html; charset=utf-8")
}

// Site returns the site file system: the directory dir if non-empty, else the embedded www/.
// ok is false when there is no site (placeholder build).
func Site(dir string) (fsys fs.FS, ok bool) {
	if dir != "" {
		return os.DirFS(dir), true
	}
	sub, err := fs.Sub(embedded, "embed/www")
	if err != nil {
		return nil, false
	}
	if _, err := fs.Stat(sub, "index.html"); err != nil {
		return nil, false
	}
	return sub, true
}

// EmbeddedData parses embed/data.txt (lines "CRC000 hex", "CRCDAT hex", "TRACK NAME hex").
// Without that file validation is disabled.
func EmbeddedData() authority.Data {
	f, err := embedded.Open("embed/data.txt")
	if err != nil {
		return authority.Data{}
	}
	defer f.Close()
	return ParseData(f)
}

// ParseData parses the data.txt format.
func ParseData(r io.Reader) authority.Data {
	d := authority.Data{Tracks: map[string]uint32{}}
	var have int
	sc := bufio.NewScanner(r)
	for sc.Scan() {
		f := strings.Fields(sc.Text())
		hex := func(s string) uint32 { v, _ := strconv.ParseUint(s, 16, 32); return uint32(v) }
		switch {
		case len(f) == 2 && f[0] == "CRC000":
			d.CRC000, have = hex(f[1]), have|1
		case len(f) == 2 && f[0] == "CRCDAT":
			d.CRCDat, have = hex(f[1]), have|2
		case len(f) == 3 && f[0] == "TRACK":
			d.Tracks[strings.ToUpper(f[1])] = hex(f[2])
		}
	}
	d.Valid = have == 3
	return d
}

// Offerer answers WebRTC offers.
type Offerer interface {
	Offer(ctx context.Context, offer webrtc.SessionDescription) (*webrtc.SessionDescription, error)
}

// GameLister lists the open games.
type GameLister interface{ Games() []proto.GameInfo }

// Config configures the HTTP handler.
type Config struct {
	Site   fs.FS // nil: placeholder page
	Name   string
	Games  GameLister
	RTC    Offerer
	Logger *slog.Logger
}

// Handler builds the HTTP handler.
func Handler(cfg Config) http.Handler {
	if cfg.Logger == nil {
		cfg.Logger = slog.Default()
	}
	started := time.Now()
	mux := http.NewServeMux()
	mux.HandleFunc("GET /api/games", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		w.Header().Set("Cache-Control", "no-store")
		_ = json.NewEncoder(w).Encode(map[string]any{"name": cfg.Name, "games": GamesJSON(cfg.Games.Games())})
	})
	mux.HandleFunc("POST /api/rtc", func(w http.ResponseWriter, r *http.Request) {
		var offer webrtc.SessionDescription
		if err := json.NewDecoder(http.MaxBytesReader(w, r.Body, 64<<10)).Decode(&offer); err != nil || offer.SDP == "" {
			http.Error(w, "bad offer", http.StatusBadRequest)
			return
		}
		ans, err := cfg.RTC.Offer(r.Context(), offer)
		if err != nil {
			cfg.Logger.Warn("rtc offer failed", "from", ClientIP(r), "err", err)
			http.Error(w, "webrtc failed", http.StatusInternalServerError)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.Header().Set("Cache-Control", "no-store")
		_ = json.NewEncoder(w).Encode(ans)
	})
	mux.HandleFunc("/", func(w http.ResponseWriter, r *http.Request) {
		if cfg.Site == nil {
			if r.URL.Path != "/" {
				http.NotFound(w, r)
				return
			}
			w.Header().Set("Content-Type", "text/html; charset=utf-8")
			fmt.Fprintf(w, "<!doctype html><title>%s</title><h1>%[1]s</h1><p>Placeholder build: the web site was not embedded (run server/build.sh).</p>", cfg.Name)
			return
		}
		serveFile(w, r, cfg.Site, started)
	})
	return logging(cfg.Logger, mux)
}

func serveFile(w http.ResponseWriter, r *http.Request, site fs.FS, started time.Time) {
	name := strings.TrimPrefix(path.Clean("/"+r.URL.Path), "/")
	if name == "" {
		name = "index.html"
	}
	f, err := site.Open(name)
	if err != nil {
		http.NotFound(w, r)
		return
	}
	defer f.Close()
	st, err := f.Stat()
	if err != nil || st.IsDir() {
		http.NotFound(w, r)
		return
	}
	rs, ok := f.(io.ReadSeeker)
	if !ok {
		b, _ := io.ReadAll(f)
		rs = bytes.NewReader(b)
	}
	mod := st.ModTime()
	if mod.IsZero() {
		mod = started
	}
	// Always revalidate (304 when unchanged): a cached SLICKS.js/.wasm from an older deployment would
	// run old game code against the new server (e.g. other track checksums).
	w.Header().Set("Cache-Control", "no-cache")
	if tag := etagFor(name, st, rs); tag != "" {
		w.Header().Set("ETag", tag)
	}
	http.ServeContent(w, r, name, mod, rs)
}

// content-hash ETags, computed once per file version (name, size, mod time)
var etags sync.Map

func etagFor(name string, st fs.FileInfo, rs io.ReadSeeker) string {
	key := fmt.Sprintf("%s|%d|%d", name, st.Size(), st.ModTime().UnixNano())
	if t, ok := etags.Load(key); ok {
		return t.(string)
	}
	h := sha256.New()
	if _, err := io.Copy(h, rs); err != nil {
		return ""
	}
	if _, err := rs.Seek(0, io.SeekStart); err != nil {
		return ""
	}
	t := fmt.Sprintf("\"%x\"", h.Sum(nil)[:12])
	etags.Store(key, t)
	return t
}

// GameJSON is the JSON form of a listed game.
type GameJSON struct {
	ID     uint32 `json:"id"`
	Name   string `json:"name"`
	Humans int    `json:"humans"`
	Max    int    `json:"max"`
	State  string `json:"state"` // "lobby" or "playing"
	Kind   string `json:"kind"`  // "server" or "host"
	IP     string `json:"ip,omitempty"`
	Port   int    `json:"port,omitempty"`
}

// GamesJSON converts the lobby list.
func GamesJSON(gs []proto.GameInfo) []GameJSON {
	out := make([]GameJSON, 0, len(gs))
	for _, g := range gs {
		j := GameJSON{ID: g.ID, Name: g.Name, Humans: int(g.Humans), Max: int(g.Max), State: "lobby", Kind: "server"}
		if g.State != 0 {
			j.State = "playing"
		}
		if g.Kind == 1 {
			j.Kind, j.IP, j.Port = "host", netip.AddrFrom4(g.IP).String(), int(g.Port)
		}
		out = append(out, j)
	}
	return out
}

// ClientIP returns the client address for logging: X-Forwarded-For (set by the reverse proxy)
// if present. It is never used for decisions.
func ClientIP(r *http.Request) string {
	if x := r.Header.Get("X-Forwarded-For"); x != "" {
		return strings.TrimSpace(strings.Split(x, ",")[0])
	}
	return r.RemoteAddr
}

func logging(log *slog.Logger, next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		log.Debug("http", "from", ClientIP(r), "method", r.Method, "path", r.URL.Path)
		next.ServeHTTP(w, r)
	})
}
