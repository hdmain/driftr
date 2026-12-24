package main

import (
	"crypto/rand"
	"fmt"
	"maps"
	"math"
	"net/netip"
	"runtime"
	"slices"
	"strings"
	"sync"
	"sync/atomic"
)

// One program, one port, many lobbies. The hub answers strangers and lists the lobbies; every lobby is a server of its own.
const (
	newLobby     = 0xFFFFFFFF // the number a player joins with to open a lobby
	listTo       = 1100       // whoever asks for the list sends this much, and never gets more back
	seatsPerHost = 16
	roomsPerHost = 3
)

type lobby struct {
	*server
	id    uint32
	born  float64
	owner netip.Addr
}

func (l *lobby) clock(now float64) float64 { return 1 + now - l.born }

type hub struct {
	send    func(netip.AddrPort, []byte)
	log     func(string, ...any)
	door    *server // never holds players, only knows how to check that addresses are real
	rooms   map[uint32]*lobby
	at      map[netip.AddrPort]*lobby
	asks    map[netip.Addr]float64 // how much each address may still ask, so one cannot keep the rest out
	limit   int
	silence float64
	lastID  uint32
	now     float64
	stepped float64
	tidyAt  float64
	pages   [][]byte
	pagesAt float64
}

func newHub(limit int, silence float64, send func(netip.AddrPort, []byte), log func(string, ...any)) *hub {
	h := &hub{send: send, log: log, limit: limit, silence: silence, rooms: map[uint32]*lobby{}, at: map[netip.AddrPort]*lobby{}, asks: map[netip.Addr]float64{}, pagesAt: -9}
	h.door = &server{send: send, log: log}
	rand.Read(h.door.secret[:])
	return h
}

func (h *hub) sorted() []*lobby {
	o := make([]*lobby, 0, len(h.rooms))
	for _, id := range slices.Sorted(maps.Keys(h.rooms)) {
		o = append(o, h.rooms[id])
	}
	return o
}

func (h *hub) count() int {
	n := 0
	for _, l := range h.rooms {
		n += l.count()
	}
	return n
}

func seatAt(l *lobby, a netip.AddrPort) *seat {
	if l != nil {
		for _, p := range l.seats {
			if p != nil && p.addr == a {
				return p
			}
		}
	}
	return nil
}

// may takes from what an address has left. Asking comes back at 20 a second.
func (h *hub) may(a netip.Addr) bool {
	left, known := h.asks[a]
	if !known {
		if len(h.asks) > 20000 {
			return false
		}
		left = 60
	}
	if left < 1 {
		return false
	}
	h.asks[a] = left - 1
	return true
}

func (h *hub) packet(from netip.AddrPort, data []byte) {
	r := &reader{b: data}
	if r.u32() != magic {
		return
	}
	version, kind := r.u8(), r.u8()
	if r.bad {
		return
	}
	switch kind {
	case kClient, kBye:
		if l := h.at[from]; l != nil {
			l.now = math.Max(l.now, l.clock(h.now))
			l.packet(from, data)
		}
	case kLobbies:
		if len(data) >= listTo && h.may(from.Addr()) {
			h.list(from, r)
		}
	case kHello, kJoin:
		if len(data) >= padTo && h.may(from.Addr()) {
			h.stranger(from, version, kind, r)
		}
	}
}

func (h *hub) hear(now float64, from netip.AddrPort, data []byte) {
	h.now = math.Max(h.now, now)
	if len(data) == 0 { // a browser that closed its tab
		if l := h.at[from]; l != nil {
			l.lost(from)
			h.sweep(l)
			delete(h.at, from)
		}
		return
	}
	h.packet(from, data)
}

func (h *hub) list(from netip.AddrPort, r *reader) {
	nonce, page := r.u32(), r.u8()
	if r.bad {
		return
	}
	if h.now-h.pagesAt > .25 {
		h.pagesAt, h.pages = h.now, [][]byte{{0}}
		for _, l := range h.sorted() {
			w := &writer{}
			w.u32(l.id)
			w.str(l.cfg.name, 60)
			w.u8(l.cfg.place)
			w.u8(l.cfg.mood)
			w.u8(l.count())
			w.u8(l.cfg.max)
			f := min(len(l.cfg.code), 1)
			if l.race.on {
				f |= 2
			}
			w.u8(f)
			p := &h.pages[len(h.pages)-1]
			if len(*p)+len(w.b) > listTo-40 {
				h.pages = append(h.pages, []byte{0})
				p = &h.pages[len(h.pages)-1]
			}
			(*p)[0]++
			*p = append(*p, w.b...)
		}
	}
	w := head(kLobbyList)
	w.u32(nonce)
	w.u16(len(h.rooms))
	w.u16(h.count())
	w.u8(page)
	w.u8(len(h.pages))
	if page < len(h.pages) {
		w.b = append(w.b, h.pages[page]...)
	} else {
		w.u8(0)
	}
	h.send(from, w.b)
}

func (h *hub) stranger(from netip.AddrPort, version, kind int, r *reader) {
	nonce := r.u32()
	if r.bad {
		return
	}
	deny := func(why string) { h.door.deny(from, nonce, why) }
	if version != protocol {
		deny("The server runs a different version of the game")
		return
	}
	if kind == kHello {
		h.door.challenge(from, nonce)
		return
	}
	if r.u64() != h.door.cookie(from, nonce) {
		return
	}
	who := readIdentity(r)
	code := cleanText(r.str(60), 12)
	r.u64()
	want := r.u32()
	if r.bad {
		return
	}
	// The answer may have been lost on the way: whoever is in already gets it again
	l := h.at[from]
	if p := seatAt(l, from); p != nil {
		if p.nonce == nonce {
			l.admit(from, nonce, who, code, true)
			return
		}
		l.drop(slices.Index(l.seats[:], p), "Joined again")
		h.sweep(l)
	}
	host := from.Addr()
	seats, owned := 0, 0
	for _, o := range h.rooms {
		if o.owner == host {
			owned++
		}
		for _, p := range o.seats {
			if p != nil && p.addr.Addr() == host {
				seats++
			}
		}
	}
	if seats >= seatsPerHost {
		deny("Too many players from your address")
		return
	}
	switch want {
	case 0:
		deny("This is a server with lobbies. Pick one from the list")
		return
	case newLobby:
		name := cleanText(r.str(60), 24)
		cfg := config{name: name, code: code, place: r.u8(), mood: r.u8(), max: r.u8(), silence: h.silence, public: true}
		f := r.u8()
		cfg.collide, cfg.traffic = f&1 != 0, f&2 != 0
		if r.bad || cfg.place >= len(placeIDs) || cfg.mood >= len(moodIDs) {
			return
		}
		if len(h.rooms) >= h.limit {
			deny("The server has no room for another lobby")
			return
		}
		if owned >= roomsPerHost {
			deny("You have too many lobbies open already")
			return
		}
		if name == "" {
			cfg.name = cleanText(who.name, 16) + "'s lobby"
		}
		h.lastID++
		id := h.lastID
		l = &lobby{id: id, born: h.now, owner: host}
		l.server = newServer(cfg, h.send, func(t string, a ...any) { h.log("[%d] %s", id, fmt.Sprintf(t, a...)) })
		l.now = l.clock(h.now)
		h.rooms[id] = l
		h.log("[%d] lobby opened: %s, %s %s", id, l.cfg.name, placeIDs[cfg.place], moodIDs[cfg.mood])
	default:
		if l = h.rooms[want]; l == nil {
			deny("That lobby is closed")
			return
		}
	}
	h.at[from] = l
	l.now = math.Max(l.now, l.clock(h.now))
	if !l.admit(from, nonce, who, code, want == newLobby) {
		h.asks[host] -= 10 // guessing is slow
	}
	if seatAt(l, from) == nil {
		delete(h.at, from)
	}
	h.pagesAt = -9
}

// sweep closes a lobby once the last player has gone.
func (h *hub) sweep(l *lobby) {
	if h.rooms[l.id] == l && l.count() == 0 {
		delete(h.rooms, l.id)
		h.pagesAt = -9
		h.log("[%d] lobby closed", l.id)
	}
}

func (h *hub) step(now float64) {
	dt := clamp(now-h.stepped, 0, .25)
	h.now, h.stepped = now, now
	for a, left := range h.asks {
		if left += dt * 20; left >= 60 {
			delete(h.asks, a)
		} else {
			h.asks[a] = left
		}
	}
	// Lobbies share nothing that changes, so every core can take some
	all := slices.Collect(maps.Values(h.rooms))
	var next atomic.Int32
	var wg sync.WaitGroup
	work := func() {
		for i := int(next.Add(1)) - 1; i < len(all); i = int(next.Add(1)) - 1 {
			all[i].step(all[i].clock(now))
		}
	}
	for range min(runtime.GOMAXPROCS(0), len(all)) - 1 {
		wg.Add(1)
		go func() { defer wg.Done(); work() }()
	}
	work()
	wg.Wait()
	for _, l := range all {
		h.sweep(l)
	}
	if now >= h.tidyAt {
		h.tidyAt = now + 1
		for a, l := range h.at {
			if seatAt(l, a) == nil {
				delete(h.at, a)
			}
		}
	}
}

func (h *hub) close() {
	for _, l := range h.rooms {
		l.server.close()
	}
}

const hubHelp = `commands:
  lobbies                     every lobby and who is in it
  close LOBBY                 close a lobby
  kick LOBBY NUMBER           remove a player
  say TEXT                    write to everybody
  quit`

// command runs a line typed in the server's window. True means quit.
func (h *hub) command(line string) bool {
	word, rest, _ := strings.Cut(strings.TrimSpace(line), " ")
	var id uint32
	n := -1
	fmt.Sscan(rest, &id, &n)
	l := h.rooms[id]
	switch word {
	case "":
	case "lobbies", "players", "status":
		fmt.Printf("%d lobbies, %d players\n", len(h.rooms), h.count())
		for _, l := range h.sorted() {
			fmt.Printf("[%d] %s\n", l.id, l.status())
		}
	case "close":
		if l == nil {
			fmt.Println("no such lobby, see: lobbies")
			break
		}
		for i := range l.seats {
			l.drop(i, "The lobby was closed")
		}
		h.sweep(l)
	case "kick":
		if l == nil || !l.kick(n) {
			fmt.Println("no such player, see: lobbies")
		} else {
			h.sweep(l)
		}
	case "say":
		for _, l := range h.rooms {
			l.say(rest)
		}
	case "quit", "exit":
		return true
	default:
		fmt.Println(hubHelp)
	}
	return false
}
