package main

import (
	"fmt"
	"net/netip"
	"sync"
	"testing"
	"time"
)

// post is a line between a hub and pretend players: what the hub sends to each address, newest last.
type post struct {
	*hub
	mail map[netip.AddrPort][][]byte
	mu   sync.Mutex
}

func newPost(limit int) *post {
	p := &post{mail: map[netip.AddrPort][][]byte{}}
	p.hub = newHub(limit, 25, func(a netip.AddrPort, b []byte) {
		p.mu.Lock()
		p.mail[a] = append(p.mail[a], b)
		p.mu.Unlock()
	}, func(string, ...any) {})
	p.step(1)
	return p
}

func (p *post) last(a netip.AddrPort, kind int) *reader {
	for i := len(p.mail[a]) - 1; i >= 0; i-- {
		if b := p.mail[a][i]; int(b[5]) == kind {
			return &reader{b: b[6:]}
		}
	}
	return nil
}

func addr(host, port int) netip.AddrPort {
	return netip.MustParseAddrPort(fmt.Sprintf("10.0.%d.%d:%d", host/250, host%250+1, port))
}

type ask struct {
	id   uint32
	code string
	name string
}

// join goes through the whole handshake and returns the welcome, or why not.
func (p *post) join(a netip.AddrPort, nonce uint32, q ask) (token uint32, why string) {
	w := head(kHello)
	w.u32(nonce)
	w.b = append(w.b, make([]byte, padTo)...)
	p.packet(a, w.b)
	r := p.last(a, kChallenge)
	if r == nil {
		return 0, "silence"
	}
	r.u32()
	cookie := r.u64()
	delete(p.mail, a)
	w = head(kJoin)
	w.u32(nonce)
	w.u64(cookie)
	(&identity{name: "A"}).put(w)
	w.str(q.code, 60)
	w.u64(0)
	w.u32(q.id)
	if q.id == newLobby {
		w.str(q.name, 60)
		w.u8(placeHighway)
		w.u8(1)
		w.u8(3)
		w.u8(3)
	}
	w.b = append(w.b, make([]byte, padTo)...)
	p.packet(a, w.b)
	if r := p.last(a, kDeny); r != nil {
		r.u32()
		return 0, r.str(90)
	}
	if r := p.last(a, kWelcome); r != nil {
		r.u32()
		return r.u32(), ""
	}
	return 0, "silence"
}

func (p *post) alive(a netip.AddrPort, token, seq uint32) {
	w := head(kClient)
	w.u32(token)
	w.u32(seq)
	w.u32(5)
	w.u16(20)
	w.u8(0)
	w.u16(0)
	w.u8(0)
	p.packet(a, w.b)
}

func (p *post) read(t *testing.T, a netip.AddrPort) (names []string, players int) {
	t.Helper()
	for page, pages := 0, 1; page < pages; page++ {
		w := head(kLobbies)
		w.u32(9)
		w.u8(page)
		w.b = append(w.b, make([]byte, listTo-len(w.b))...)
		p.packet(a, w.b)
		b := p.mail[a][len(p.mail[a])-1]
		if len(b) > len(w.b) {
			t.Fatalf("a list of %d bytes for a question of %d", len(b), len(w.b))
		}
		r := p.last(a, kLobbyList)
		r.u32()
		r.u16()
		players = r.u16()
		r.u8()
		pages = r.u8()
		for n := r.u8(); n > 0; n-- {
			r.u32()
			names = append(names, r.str(60))
			r.take(5)
		}
		if r.bad || len(r.b) != 0 {
			t.Fatal("the list does not add up")
		}
	}
	return names, players
}

func TestLobbies(t *testing.T) {
	p := newPost(4)
	a, b, c := addr(1, 1), addr(2, 1), addr(3, 1)
	want := func(why, has string) {
		t.Helper()
		if why != has {
			t.Fatalf("got %q, want %q", why, has)
		}
	}
	ta, why := p.join(a, 1, ask{id: newLobby, name: "One"})
	want(why, "")
	if again, _ := p.join(a, 1, ask{id: newLobby, name: "One"}); again != ta || len(p.rooms) != 1 {
		t.Fatal("asking twice opened a second lobby")
	}
	tb, why := p.join(b, 2, ask{id: newLobby, name: "Two", code: "XY"})
	want(why, "")
	_, why = p.join(c, 3, ask{id: 2})
	want(why, "This server needs a join code")
	_, why = p.join(c, 4, ask{id: 2, code: "no"})
	want(why, "Wrong join code")
	_, why = p.join(c, 5, ask{})
	want(why, "This is a server with lobbies. Pick one from the list")
	_, why = p.join(c, 6, ask{id: 77})
	want(why, "That lobby is closed")
	tc, why := p.join(c, 7, ask{id: 2, code: "XY"})
	want(why, "")
	if names, n := p.read(t, addr(9, 1)); len(names) != 2 || n != 3 || names[1] != "Two" {
		t.Fatal("list:", names, n)
	}
	// What one lobby does never reaches the other
	p.rooms[2].setMap(0, 0)
	if p.rooms[1].cfg.place != placeHighway || p.rooms[1].leader != 0 || p.rooms[2].count() != 2 {
		t.Fatal("lobbies are not separate")
	}
	// The owner leaves: the lobby lives on with a new leader, and closes after the last one
	bye := func(x netip.AddrPort, token uint32) {
		w := head(kBye)
		w.u32(token)
		p.packet(x, w.b)
		p.step(p.now + .01)
	}
	bye(b, tb)
	if l := p.rooms[2]; l == nil || l.seats[l.leader].addr != c {
		t.Fatal("no new leader")
	}
	bye(c, tc+1)
	if p.rooms[2] == nil {
		t.Fatal("a wrong token closed the lobby")
	}
	bye(c, tc)
	if p.rooms[2] != nil {
		t.Fatal("an empty lobby stayed open")
	}
	// Moving straight from one lobby to another
	if _, why = p.join(a, 50, ask{id: newLobby}); why != "" || len(p.rooms) != 1 || p.count() != 1 {
		t.Fatal("moving:", why, len(p.rooms), p.count())
	}
	for now := p.now; p.now < now+27; {
		p.step(p.now + .2)
	}
	if len(p.rooms) != 0 || len(p.at) != 0 || len(p.asks) != 0 {
		t.Fatal("silent players left something behind")
	}
}

func TestLimits(t *testing.T) {
	p := newPost(30)
	for i := 0; i < 40; i++ {
		_, why := p.join(addr(i, 1), 1, ask{id: newLobby, name: "A lobby with a long name"})
		if (why == "") != (i < 30) {
			t.Fatal(i, why)
		}
	}
	if names, _ := p.read(t, addr(200, 1)); len(names) != 30 {
		t.Fatal("list has", len(names))
	}
	p = newPost(30)
	for i := 0; i < 5; i++ {
		if _, why := p.join(addr(1, i+1), 1, ask{id: newLobby}); (why == "") != (i < roomsPerHost) {
			t.Fatal(i, why)
		}
	}
	// Somebody who floods is ignored, everybody else still gets in
	for i := 0; i < 500; i++ {
		p.join(addr(7, 5), uint32(i+1), ask{id: 1, code: "x"})
	}
	n := len(p.mail[addr(7, 5)])
	p.join(addr(7, 5), 999, ask{id: 1})
	if len(p.mail[addr(7, 5)]) > n {
		t.Fatal("the flood is still answered")
	}
	if _, why := p.join(addr(8, 5), 1, ask{id: 1}); why != "" {
		t.Fatal("a flood keeps others out:", why)
	}
}

func FuzzHub(f *testing.F) {
	p := newPost(5)
	a, b := addr(1, 1), addr(2, 1)
	f.Add([]byte{kLobbies, 1, 2, 3, 4, 0})
	f.Add([]byte{kJoin, 1, 2, 3, 4})
	f.Fuzz(func(t *testing.T, body []byte) {
		clear(p.mail)
		token, _ := p.join(a, 1, ask{id: newLobby})
		p.alive(a, token, 1)
		w := &writer{}
		w.u32(magic)
		w.u8(protocol)
		w.b = append(w.b, body...)
		p.packet(a, w.b)
		w.b = append(w.b, make([]byte, listTo)...)
		p.packet(b, w.b)
		// The same bytes behind a cookie that is good
		j := head(kJoin)
		j.u32(3)
		j.u64(p.door.cookie(b, 3))
		j.b = append(append(j.b, body...), make([]byte, padTo)...)
		p.packet(b, j.b)
		p.step(p.now + .1)
	})
}

// BenchmarkFull is one step of 50 lobbies with 12 players each, all in traffic.
func BenchmarkFull(b *testing.B) {
	h := newHub(50, 1e9, func(netip.AddrPort, []byte) {}, func(string, ...any) {})
	h.step(1)
	for i := 0; i < 50; i++ {
		l := &lobby{id: uint32(i + 1), born: 1}
		l.server = newServer(config{max: 12, place: placeHighway, traffic: true, silence: 1e9}, h.send, h.log)
		for k := range l.seats {
			n := l.road.at(float64(k * 500))
			l.seats[k] = &seat{addr: addr(i, k+1), hint: -1, heard: 1e8, carAt: 1e8, car: &carState{pos: n.p, vel: n.dir.mul(30), mapNo: 1}}
		}
		h.rooms[l.id] = l
	}
	t0 := time.Now()
	h.step(h.now + .004)
	b.Log("first step", time.Since(t0))
	for b.Loop() {
		h.step(h.now + .004)
		for _, l := range h.rooms {
			for _, p := range l.seats {
				p.ch.out = nil
			}
		}
	}
}
