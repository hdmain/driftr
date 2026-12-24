package main

import (
	"bufio"
	"bytes"
	"encoding/binary"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/netip"
	"strings"
	"testing"
	"testing/fstest"
	"time"
)

func masked(op byte, b []byte) []byte {
	f := []byte{0x80 | op}
	if len(b) < 126 {
		f = append(f, 0x80|byte(len(b)))
	} else {
		f = binary.BigEndian.AppendUint16(append(f, 0x80|126), uint16(len(b)))
	}
	key := []byte{1, 2, 3, 4}
	f = append(f, key...)
	for i, c := range b {
		f = append(f, c^key[i&3])
	}
	return f
}

func dial(t *testing.T, at, origin string) (net.Conn, *bufio.Reader, int) {
	t.Helper()
	c, err := net.Dial("tcp", at)
	if err != nil {
		t.Fatal(err)
	}
	c.SetDeadline(time.Now().Add(5 * time.Second))
	fmt.Fprintf(c, "GET /ws HTTP/1.1\r\nHost: %s\r\nOrigin: %s\r\nConnection: keep-alive, Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n", at, origin)
	r := bufio.NewReader(c)
	res, err := http.ReadResponse(r, nil)
	if err != nil {
		t.Fatal(err)
	}
	if res.StatusCode == 101 && res.Header.Get("Sec-WebSocket-Accept") != "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=" {
		t.Fatal("wrong accept key")
	}
	return c, r, res.StatusCode
}

func TestBrowsers(t *testing.T) {
	in := make(chan packet, 100)
	g := newGateway(in)
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	defer l.Close()
	go serveWeb(l, g, fstest.MapFS{"index.html": {Data: []byte("plain")}, "index.html.gz": {Data: []byte("packed")}})
	at := l.Addr().String()

	if _, _, code := dial(t, at, "http://evil.example"); code != http.StatusForbidden {
		t.Fatalf("a stranger's page got %d", code)
	}
	c, r, code := dial(t, at, "http://"+at)
	if code != 101 {
		t.Fatalf("got %d", code)
	}
	for _, n := range []int{1, 125, 126, 1200} {
		want := bytes.Repeat([]byte{7}, n)
		c.Write(masked(2, want))
		p := <-in
		if !bytes.Equal(p.data, want) || p.from.Addr().Is4() || p.from.Addr().Unmap() != netip.MustParseAddr("127.0.0.1") {
			t.Fatalf("%d bytes arrived as %d from %v", n, len(p.data), p.from)
		}
		g.send(p.from, want)
		h := make([]byte, 2)
		io.ReadFull(r, h)
		size := int(h[1])
		if size == 126 {
			io.ReadFull(r, h)
			size = int(binary.BigEndian.Uint16(h))
		}
		back := make([]byte, size)
		io.ReadFull(r, back)
		if !bytes.Equal(back, want) {
			t.Fatalf("%d bytes came back as %d", n, size)
		}
	}
	c.Close()
	if p := <-in; len(p.data) != 0 {
		t.Fatal("nobody noticed the browser leaving")
	}
	for name, bad := range map[string][]byte{"unmasked": {0x82, 1, 5}, "piece": {0x02, 0x81, 0, 0, 0, 0, 1}, "huge": {0x82, 0xFE, 0xFF, 0xFF}, "text": masked(1, []byte("hi"))} {
		c, r, _ := dial(t, at, "http://"+at)
		c.Write(bad)
		if _, err := r.ReadByte(); err != io.EOF && (err == nil || !strings.Contains(err.Error(), "reset")) {
			t.Fatalf("%s: %v", name, err)
		}
		<-in
	}
	for enc, want := range map[string]string{"gzip": "packed", "identity": "plain"} {
		q, _ := http.NewRequest("GET", "http://"+at+"/", nil)
		q.Header.Set("Accept-Encoding", enc)
		res, err := http.DefaultClient.Do(q)
		if err != nil {
			t.Fatal(err)
		}
		if b, _ := io.ReadAll(res.Body); string(b) != want {
			t.Fatalf("%s: %q", enc, b)
		}
	}
	if res, _ := http.Get("http://" + at + "/../main.go"); res.StatusCode != 404 {
		t.Fatal("read outside")
	}
}

// Somebody in a browser and somebody in the game meet in one lobby, and closing the tab frees the seat at once.
func TestMixedLobby(t *testing.T) {
	p := newPost(5)
	game, tab := addr(1, 5000), webAddr(addr(1, 5000))
	if _, why := p.join(game, 1, ask{id: newLobby, name: "Mixed"}); why != "" {
		t.Fatal(why)
	}
	if _, why := p.join(tab, 2, ask{id: 1}); why != "" {
		t.Fatal(why)
	}
	if n := p.rooms[1].count(); n != 2 {
		t.Fatalf("%d players", n)
	}
	p.hear(2, tab, nil)
	if n := p.rooms[1].count(); n != 1 {
		t.Fatalf("%d players after one left", n)
	}
	p.hear(2, game, nil)
	if len(p.rooms) != 0 {
		t.Fatal("the lobby stayed open")
	}
}
