package main

import (
	"bufio"
	"crypto/sha1"
	"encoding/base64"
	"encoding/binary"
	"errors"
	"io"
	"io/fs"
	"log"
	"net"
	"net/http"
	"net/netip"
	"net/url"
	"path"
	"strings"
	"sync"
	"time"
)

// Browsers cannot speak UDP, so they send the very same packets over a WebSocket, one packet a message.
// To the lobbies such a player is one more address. It is an IPv6 one, so it never collides with a UDP player's.
const (
	socketsPerHost = 40
	socketsMost    = 1000
	waiting        = 96 // packets a slow line may have queued before new ones are dropped
	largest        = 2048
)

type gateway struct {
	mu    sync.RWMutex
	conns map[netip.AddrPort]*socket
	hosts map[netip.Addr]int
	in    chan<- packet
}

type socket struct {
	out  chan []byte
	done chan struct{}
}

func newGateway(in chan<- packet) *gateway {
	return &gateway{conns: map[netip.AddrPort]*socket{}, hosts: map[netip.Addr]int{}, in: in}
}

func webAddr(a netip.AddrPort) netip.AddrPort {
	return netip.AddrPortFrom(netip.AddrFrom16(a.Addr().WithZone("").As16()), a.Port())
}

func (g *gateway) send(to netip.AddrPort, b []byte) {
	g.mu.RLock()
	s := g.conns[to]
	g.mu.RUnlock()
	if s == nil {
		return
	}
	select {
	case s.out <- b:
	default: // like UDP: what does not fit is lost, and the protocol copes
	}
}

func (g *gateway) enter(a netip.AddrPort) *socket {
	g.mu.Lock()
	defer g.mu.Unlock()
	if len(g.conns) >= socketsMost || g.hosts[a.Addr()] >= socketsPerHost || g.conns[a] != nil {
		return nil
	}
	s := &socket{out: make(chan []byte, waiting), done: make(chan struct{})}
	g.conns[a] = s
	g.hosts[a.Addr()]++
	return s
}

func (g *gateway) leave(a netip.AddrPort) {
	g.mu.Lock()
	delete(g.conns, a)
	if g.hosts[a.Addr()]--; g.hosts[a.Addr()] <= 0 {
		delete(g.hosts, a.Addr())
	}
	g.mu.Unlock()
	g.in <- packet{from: a} // no data: this one is gone
}

func hasToken(h http.Header, key, want string) bool {
	for _, v := range h.Values(key) {
		for _, t := range strings.Split(v, ",") {
			if strings.EqualFold(strings.TrimSpace(t), want) {
				return true
			}
		}
	}
	return false
}

func (g *gateway) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	key := r.Header.Get("Sec-WebSocket-Key")
	if r.Method != http.MethodGet || key == "" || !hasToken(r.Header, "Connection", "upgrade") || !hasToken(r.Header, "Upgrade", "websocket") || r.Header.Get("Sec-WebSocket-Version") != "13" {
		http.Error(w, "this address is for the game", http.StatusBadRequest)
		return
	}
	// Only pages from this server may use it, not any page somebody happens to visit
	if o, err := url.Parse(r.Header.Get("Origin")); err != nil || !strings.EqualFold(o.Host, r.Host) {
		http.Error(w, "wrong origin", http.StatusForbidden)
		return
	}
	from, err := netip.ParseAddrPort(r.RemoteAddr)
	if err != nil {
		http.Error(w, "no address", http.StatusBadRequest)
		return
	}
	from = webAddr(from)
	s := g.enter(from)
	if s == nil {
		http.Error(w, "too many connections", http.StatusServiceUnavailable)
		return
	}
	defer g.leave(from)
	conn, rw, err := http.NewResponseController(w).Hijack()
	if err != nil {
		return
	}
	defer conn.Close()
	sum := sha1.Sum([]byte(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"))
	conn.SetDeadline(time.Now().Add(10 * time.Second))
	if _, err := conn.Write([]byte("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + base64.StdEncoding.EncodeToString(sum[:]) + "\r\n\r\n")); err != nil {
		return
	}
	go s.write(conn)
	defer close(s.done)
	s.read(conn, rw.Reader, func(b []byte) {
		select {
		case g.in <- packet{from, b}:
		default:
		}
	})
}

func frame(op byte, b []byte) []byte {
	f := make([]byte, 0, len(b)+4)
	f = append(f, 0x80|op)
	if len(b) < 126 {
		f = append(f, byte(len(b)))
	} else {
		f = binary.BigEndian.AppendUint16(append(f, 126), uint16(len(b)))
	}
	return append(f, b...)
}

func (s *socket) write(conn net.Conn) {
	for {
		select {
		case b := <-s.out:
			// Whatever else is waiting goes out in the same go
			f := frame(2, b)
			for len(f) < 16000 && len(s.out) > 0 {
				f = append(f, frame(2, <-s.out)...)
			}
			conn.SetWriteDeadline(time.Now().Add(8 * time.Second))
			if _, err := conn.Write(f); err != nil {
				conn.Close()
				return
			}
		case <-s.done:
			return
		}
	}
}

var errFrame = errors.New("bad frame")

// readFrame takes one message. The game never splits any, so pieces are refused.
func readFrame(r *bufio.Reader) (op byte, b []byte, err error) {
	var h [8]byte
	if _, err = io.ReadFull(r, h[:2]); err != nil {
		return
	}
	op = h[0] & 15
	n := int(h[1] & 127)
	if h[0]&0xF0 != 0x80 || h[1]&0x80 == 0 || n == 127 {
		return 0, nil, errFrame
	}
	if n == 126 {
		if _, err = io.ReadFull(r, h[:2]); err != nil {
			return
		}
		n = int(binary.BigEndian.Uint16(h[:2]))
	}
	if n > largest || op >= 8 && n > 125 {
		return 0, nil, errFrame
	}
	if _, err = io.ReadFull(r, h[:4]); err != nil {
		return
	}
	b = make([]byte, n)
	if _, err = io.ReadFull(r, b); err != nil {
		return
	}
	for i := range b {
		b[i] ^= h[i&3]
	}
	return
}

func (s *socket) read(conn net.Conn, r *bufio.Reader, fn func([]byte)) {
	for {
		conn.SetReadDeadline(time.Now().Add(40 * time.Second)) // the game talks many times a second
		op, b, err := readFrame(r)
		if err != nil {
			return
		}
		switch op {
		case 2:
			if len(b) > 0 {
				fn(b)
			}
		case 8:
			return
		case 9, 10: // browsers never ping
		default:
			return
		}
	}
}

// pages hands out the browser version. Its files lie packed, every browser unpacks them itself.
func pages(files fs.FS) http.Handler {
	types := map[string]string{".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8", ".wasm": "application/wasm", ".json": "application/json", ".bin": "application/octet-stream", ".png": "image/png", ".webp": "image/webp", ".jpg": "image/jpeg", ".ogg": "audio/ogg", ".woff2": "font/woff2", ".ttf": "font/ttf", ".txt": "text/plain; charset=utf-8"}
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Method != http.MethodGet && r.Method != http.MethodHead {
			http.Error(w, "no", http.StatusMethodNotAllowed)
			return
		}
		name := strings.TrimPrefix(path.Clean("/"+r.URL.Path), "/")
		if name == "" {
			name = "index.html"
		}
		h := w.Header()
		b, err := fs.ReadFile(files, name+".gz")
		if err == nil && strings.Contains(r.Header.Get("Accept-Encoding"), "gzip") {
			h.Set("Content-Encoding", "gzip")
		} else if b, err = fs.ReadFile(files, name); err != nil {
			http.NotFound(w, r)
			return
		}
		h.Set("Content-Type", types[path.Ext(name)])
		h.Set("X-Content-Type-Options", "nosniff")
		h.Set("X-Frame-Options", "SAMEORIGIN")
		h.Set("Referrer-Policy", "no-referrer")
		sum := sha1.Sum(b)
		tag := `"` + base64.RawURLEncoding.EncodeToString(sum[:9]) + `"`
		h.Set("ETag", tag)
		h.Set("Cache-Control", "no-cache") // ask every time, answered in a few bytes when nothing changed
		if r.Header.Get("If-None-Match") == tag {
			w.WriteHeader(http.StatusNotModified)
			return
		}
		http.ServeContent(w, r, "", time.Time{}, strings.NewReader(string(b)))
	})
}

func serveWeb(l net.Listener, g *gateway, files fs.FS) {
	mux := http.NewServeMux()
	mux.Handle("/ws", g)
	mux.Handle("/", pages(files))
	srv := &http.Server{Handler: mux, ReadHeaderTimeout: 10 * time.Second, IdleTimeout: 60 * time.Second, MaxHeaderBytes: 1 << 14, ErrorLog: log.New(io.Discard, "", 0)}
	srv.Serve(l)
}
