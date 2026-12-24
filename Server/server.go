package main

import (
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"encoding/binary"
	"fmt"
	mrand "math/rand/v2"
	"net/netip"
	"slices"
	"strings"
	"sync"
	"time"

	"math"
)

var (
	placeIDs = []string{"touge", "city", "docks", "highway", "circuit", "snow", "airfield", "biedronka"}
	moodIDs  = []string{"sunset", "midnight", "clear", "storm", "snow"}
)

const (
	placeHighway = 3
	sendEvery    = 1 / 30.0
)

type config struct {
	name, code  string
	max         int
	place, mood int
	collide     bool
	traffic     bool
	admin       uint64  // whoever joins with this key leads. Without one it is whoever has been here longest
	public      bool    // strangers play here, so what they write to each other is not logged
	silence     float64 // seconds without a word before a player counts as gone
}

type seat struct {
	addr           netip.AddrPort
	token, nonce   uint32
	seq, sentSeq   uint32
	clientMs       uint32
	carMs          uint32
	heard, joined  float64
	carAt, rtt     float64
	pushes, bumps  float64 // how much each player has asked for lately, so nobody can flood the rest
	talk           float64
	who            identity
	car            *carState // nil while loading a map
	ch             channel
	hint           int
	along          float64 // where on the expressway the car was last, metres
	admin, dropped bool
	surrounded     bool // has had the traffic filled in round the car
}

type finish struct {
	id   int
	ms   uint32
	name string
}

type race struct {
	no      int
	startMs uint32
	on      bool
	grid    []int
	done    []finish
	endAt   float64
}

// server is driven by one goroutine: packet for each packet, step many times a second.
type server struct {
	cfg     config
	send    func(netip.AddrPort, []byte)
	log     func(string, ...any)
	secret  [32]byte
	seats   [maxPlayers]*seat
	mapNo   int
	leader  int
	road    *course
	traffic *traffic
	race    race
	now     float64
	stepped float64 // packets move the clock too, but only step makes time pass
	acc     float64
	sendAt  float64
	carsAt  float64
	carTick int
	hellos  float64
}

func newServer(cfg config, send func(netip.AddrPort, []byte), log func(string, ...any)) *server {
	cfg.name = cleanText(cfg.name, 24)
	if cfg.name == "" {
		cfg.name = "DRIFTR SERVER"
	}
	cfg.code = cleanText(cfg.code, 12)
	cfg.max = min(max(cfg.max, 1), maxPlayers)
	if cfg.silence == 0 {
		cfg.silence = 25
	}
	s := &server{cfg: cfg, send: send, log: log, mapNo: 1, leader: -1, road: theHighway(), hellos: 60}
	rand.Read(s.secret[:])
	return s
}

// Every lobby drives on the same road. Nothing changes it once it is built
var theHighway = sync.OnceValue(makeHighway)

func (s *server) ms(now float64) uint32 { return uint32(int64(now * 1000)) }

func (s *server) count() int {
	n := 0
	for _, p := range s.seats {
		if p != nil {
			n++
		}
	}
	return n
}

func (s *server) all(m []byte, except int) {
	for i, p := range s.seats {
		if p != nil && i != except {
			p.ch.send(m)
		}
	}
}

func flags(collide, traffic bool) int {
	f := 0
	if collide {
		f |= 1
	}
	if traffic {
		f |= 2
	}
	return f
}

func (s *server) mapMsg() []byte {
	w := tell(mMap)
	w.u8(s.cfg.place)
	w.u8(s.cfg.mood)
	w.u8(s.mapNo)
	w.u8(s.cfg.max)
	w.u8(flags(s.cfg.collide, s.cfg.traffic))
	w.str(s.cfg.name, 60)
	return w.b
}

func (s *server) raceMsg() []byte {
	w := tell(mRace)
	w.u16(s.race.no)
	w.u32(s.race.startMs)
	w.u8(len(s.race.grid))
	for _, g := range s.race.grid {
		w.u8(g)
	}
	return w.b
}

func (s *server) whoMsg(id int) []byte {
	w := tell(mWho)
	w.u8(id)
	s.seats[id].who.put(w)
	return w.b
}

func (s *server) leadMsg() []byte {
	w := tell(mLead)
	w.u8(s.leader)
	return w.b
}

func (s *server) pickLeader() {
	best := -1
	for i, p := range s.seats {
		if p == nil {
			continue
		}
		if best >= 0 {
			b := s.seats[best]
			if b.admin && !p.admin || b.admin == p.admin && b.joined <= p.joined {
				continue
			}
		}
		best = i
	}
	if best != s.leader {
		s.leader = best
		s.all(s.leadMsg(), -1)
	}
}

func (s *server) bye(p *seat, why string) {
	w := head(kBye)
	w.u32(p.token)
	w.str(why, 60)
	s.send(p.addr, w.b)
}

func (s *server) drop(id int, why string) {
	p := s.seats[id]
	if p == nil {
		return
	}
	s.log("%s left (%s)", p.who.name, why)
	s.bye(p, why)
	p.dropped = true
	s.seats[id] = nil
	w := tell(mLeft)
	w.u8(id)
	w.str(why, 60)
	s.all(w.b, -1)
	s.pickLeader()
	s.race.grid = slices.DeleteFunc(s.race.grid, func(g int) bool { return g == id })
	s.endRaceIfDone()
}

func (s *server) close() {
	for _, p := range s.seats {
		if p != nil {
			for i := 0; i < 3; i++ {
				s.bye(p, "The host closed the server")
			}
		}
	}
}

func (s *server) setMap(place, mood int) {
	s.cfg.place, s.cfg.mood = place, mood
	s.mapNo = s.mapNo%255 + 1
	s.traffic = nil
	s.race = race{no: s.race.no}
	for _, p := range s.seats {
		if p != nil {
			p.car, p.hint, p.surrounded = nil, -1, false
		}
	}
	s.all(s.mapMsg(), -1)
	s.log("map: %s %s", placeIDs[place], moodIDs[mood])
}

func (s *server) startRace() bool {
	var grid []int
	for i, p := range s.seats {
		if p != nil && p.car != nil {
			grid = append(grid, i)
		}
	}
	if len(grid) == 0 {
		return false
	}
	mrand.Shuffle(len(grid), func(i, j int) { grid[i], grid[j] = grid[j], grid[i] })
	s.race = race{no: s.race.no%60000 + 1, on: true, grid: grid, startMs: s.ms(s.now) + 6000}
	s.all(s.raceMsg(), -1)
	s.log("race %d with %d cars", s.race.no, len(grid))
	return true
}

func (s *server) stopRace() {
	if !s.race.on {
		return
	}
	s.race.on = false
	w := tell(mRaceOver)
	w.u16(s.race.no)
	s.all(w.b, -1)
	s.log("race %d over", s.race.no)
}

func (s *server) finished(id int) bool {
	return slices.ContainsFunc(s.race.done, func(f finish) bool { return f.id == id })
}

func (s *server) endRaceIfDone() {
	for _, g := range s.race.grid {
		if !s.finished(g) {
			return
		}
	}
	s.stopRace()
}

func (s *server) kick(id int) bool {
	if id < 0 || id >= maxPlayers || s.seats[id] == nil {
		return false
	}
	s.drop(id, "Removed by the host")
	return true
}

func (s *server) say(text string) {
	w := tell(mSay)
	w.u8(255)
	w.str(cleanText(text, 90), 200)
	s.all(w.b, -1)
}

func (s *server) status() string {
	var o strings.Builder
	fmt.Fprintf(&o, "%s  %s %s  players %d/%d", s.cfg.name, placeIDs[s.cfg.place], moodIDs[s.cfg.mood], s.count(), s.cfg.max)
	if s.race.on {
		o.WriteString("  race running")
	}
	for i, p := range s.seats {
		if p == nil {
			continue
		}
		fmt.Fprintf(&o, "\n  %2d  %-16s ping %.0f ms", i, p.who.name, p.rtt*1000)
		if i == s.leader {
			o.WriteString("  leader")
		}
	}
	return o.String()
}

// cookie proves that whoever asks to join really receives mail at that address.
func (s *server) cookie(a netip.AddrPort, nonce uint32) uint64 {
	h := hmac.New(sha256.New, s.secret[:])
	h.Write([]byte(a.String()))
	h.Write(binary.LittleEndian.AppendUint32(nil, nonce))
	return binary.LittleEndian.Uint64(h.Sum(nil))
}

func (s *server) packet(from netip.AddrPort, data []byte) {
	r := &reader{b: data}
	if r.u32() != magic {
		return
	}
	version, kind := r.u8(), r.u8()
	if r.bad {
		return
	}
	switch kind {
	case kQuery, kHello, kJoin:
		if len(data) >= padTo && s.hellos >= 1 {
			s.hellos--
			s.stranger(from, version, kind, r)
		}
	case kClient, kBye:
		if version != protocol {
			return
		}
		token := r.u32()
		for i, p := range s.seats {
			if p == nil || p.token != token || p.addr != from {
				continue
			}
			if kind == kBye {
				s.drop(i, "Quit")
			} else {
				s.player(i, p, r)
			}
			return
		}
	}
}

// lost is called when the line to somebody breaks. UDP never tells, WebSockets do.
func (s *server) lost(from netip.AddrPort) {
	for i, p := range s.seats {
		if p != nil && p.addr == from {
			s.drop(i, "Quit")
		}
	}
}

// stranger answers those who are not in the game yet.
func (s *server) stranger(from netip.AddrPort, version, kind int, r *reader) {
	nonce := r.u32()
	if r.bad {
		return
	}
	deny := func(why string) { s.deny(from, nonce, why) }
	if kind == kQuery {
		w := head(kInfo)
		w.u32(nonce)
		w.str(s.cfg.name, 60)
		w.u8(s.cfg.place)
		w.u8(s.cfg.mood)
		w.u8(s.count())
		w.u8(s.cfg.max)
		w.u8(min(len(s.cfg.code), 1))
		s.send(from, w.b)
		return
	}
	if version != protocol {
		deny("The server runs a different version of the game")
		return
	}
	if kind == kHello {
		s.challenge(from, nonce)
		return
	}
	if r.u64() != s.cookie(from, nonce) {
		return
	}
	who := readIdentity(r)
	code := cleanText(r.str(60), 12)
	admin := r.u64()
	if r.bad {
		return
	}
	if !s.admit(from, nonce, who, code, s.cfg.admin != 0 && admin == s.cfg.admin) {
		s.hellos -= 4 // guessing is slow
	}
}

func (s *server) deny(to netip.AddrPort, nonce uint32, why string) {
	w := head(kDeny)
	w.u32(nonce)
	w.str(why, 90)
	s.send(to, w.b)
}

func (s *server) challenge(to netip.AddrPort, nonce uint32) {
	w := head(kChallenge)
	w.u32(nonce)
	w.u64(s.cookie(to, nonce))
	s.send(to, w.b)
}

// admit gives somebody a seat, or welcomes them again. False means the join code was wrong.
func (s *server) admit(from netip.AddrPort, nonce uint32, who identity, code string, boss bool) bool {
	deny := func(why string) { s.deny(from, nonce, why) }
	id := slices.IndexFunc(s.seats[:], func(p *seat) bool { return p != nil && p.addr == from })
	if id >= 0 && s.seats[id].nonce != nonce {
		s.drop(id, "Joined again")
		id = -1
	}
	if id < 0 {
		if code != s.cfg.code && s.cfg.code != "" && !boss {
			if code == "" {
				deny("This server needs a join code")
			} else {
				deny("Wrong join code")
			}
			return false
		}
		if s.count() >= s.cfg.max {
			deny("The server is full")
			return true
		}
		id = slices.Index(s.seats[:], nil)
		who.name = s.uniqueName(who.name)
		p := &seat{addr: from, nonce: nonce, token: mrand.Uint32() | 1, heard: s.now, joined: s.now, rtt: .05, who: who, hint: -1, admin: boss}
		s.seats[id] = p
		p.ch.send(s.mapMsg())
		for i, o := range s.seats {
			if o != nil {
				p.ch.send(s.whoMsg(i))
			}
		}
		p.ch.send(s.leadMsg())
		if s.race.on {
			p.ch.send(s.raceMsg())
		}
		s.all(s.whoMsg(id), id)
		s.log("%s joined from %s", who.name, from)
		s.pickLeader()
	}
	w := head(kWelcome)
	w.u32(nonce)
	w.u32(s.seats[id].token)
	w.u8(id)
	s.send(from, w.b)
	return true
}

func (s *server) uniqueName(name string) string {
	taken := func(n string) bool {
		return slices.ContainsFunc(s.seats[:], func(p *seat) bool { return p != nil && p.who.name == n })
	}
	try := name
	for i := 2; taken(try); i++ {
		try = fmt.Sprintf("%s %d", cleanText(name, 13), i)
	}
	return try
}

func (s *server) player(id int, p *seat, r *reader) {
	seq, ms := r.u32(), r.u32()
	rtt := float64(r.u16()) / 1000
	var car *carState
	if r.u8() != 0 {
		c, ok := readState(r)
		if !ok {
			return
		}
		if c.mapNo == s.mapNo {
			car = &c
		}
	}
	if r.bad {
		return
	}
	p.heard = s.now
	if int32(seq-p.seq) > 0 {
		p.seq, p.clientMs, p.rtt = seq, ms, clamp(rtt, 0, 2)
		p.carAt, p.carMs, p.car = s.now, ms, car
	}
	p.ch.read(r, func(m *reader) {
		if !p.dropped {
			s.event(id, p, m)
		}
	})
}

func (s *server) event(id int, p *seat, r *reader) {
	boss := id == s.leader
	switch r.u8() {
	case mWho:
		who := readIdentity(r)
		if r.bad {
			return
		}
		who.name = p.who.name
		p.who = who
		s.all(s.whoMsg(id), -1)
	case mSay:
		text := cleanText(r.str(200), 90)
		if text == "" || p.talk > 4 {
			return
		}
		p.talk++
		w := tell(mSay)
		w.u8(id)
		w.str(text, 200)
		s.all(w.b, -1)
		if !s.cfg.public {
			s.log("%s: %s", p.who.name, text)
		}
	case mPush:
		i := r.u16()
		at := vec{r.f32(), r.f32(), 0}
		jx, jy := r.f32(), r.f32()
		if r.bad || s.traffic == nil || i >= len(s.traffic.cars) || p.car == nil || p.pushes > 40 {
			return
		}
		p.pushes++
		c := &s.traffic.cars[i]
		if !c.on || math.Hypot(c.pos.x-p.car.pos.x, c.pos.y-p.car.pos.y) > 60 {
			return
		}
		k := math.Min(1, c.model().mass*35/math.Max(1, math.Hypot(jx, jy)))
		arm := vec{at.x - c.pos.x, at.y - c.pos.y, 0}
		arm = arm.mul(math.Min(1, 9/math.Max(1, arm.length())))
		c.push(c.pos.add(arm), jx*k, jy*k)
	case mBump:
		o := r.u8()
		at := vec{r.f32(), r.f32(), r.f32()}
		dx, dy := r.f32(), r.f32()
		if r.bad || !s.cfg.collide || o >= maxPlayers || o == id || s.seats[o] == nil || s.seats[o].car == nil || p.car == nil || p.bumps > 12 {
			return
		}
		p.bumps++
		if s.seats[o].car.pos.sub(p.car.pos).length() > 60 || math.Hypot(dx, dy) > 60 {
			return
		}
		w := tell(mBump)
		w.u8(id)
		for _, v := range []float64{at.x, at.y, at.z, dx, dy} {
			w.f32(v)
		}
		s.seats[o].ch.send(w.b)
	case mMap:
		place, mood := r.u8(), r.u8()
		if !r.bad && boss && place < len(placeIDs) && mood < len(moodIDs) {
			s.setMap(place, mood)
		}
	case mRules:
		f := r.u8()
		if r.bad || !boss {
			return
		}
		s.setRules(f&1 != 0, f&2 != 0)
	case mStart:
		if boss {
			s.startRace()
		}
	case mStop:
		if boss {
			s.stopRace()
		}
	case mKick:
		if o := r.u8(); !r.bad && boss && o != id {
			s.kick(o)
		}
	case mFinish:
		no, ms := r.u16(), r.u32()
		if r.bad || !s.race.on || no != s.race.no || !slices.Contains(s.race.grid, id) || s.finished(id) {
			return
		}
		// A time the clock here cannot confirm does not count
		if real := float64(int32(s.ms(s.now) - s.race.startMs)); real < 5000 || math.Abs(real-float64(ms)) > 3000 {
			return
		}
		s.race.done = append(s.race.done, finish{id, ms, p.who.name})
		if s.race.endAt == 0 {
			s.race.endAt = s.now + 60
		}
		w := tell(mFinish)
		w.u16(no)
		w.u8(id)
		w.u32(ms)
		w.str(p.who.name, 40)
		s.all(w.b, -1)
		s.log("%s finished in %.2f s", p.who.name, float64(ms)/1000)
		s.endRaceIfDone()
	}
}

func (s *server) setRules(collide, traffic bool) {
	s.cfg.collide, s.cfg.traffic = collide, traffic
	if !traffic {
		s.traffic = nil
		for _, p := range s.seats {
			if p != nil {
				p.surrounded = false
			}
		}
	}
	w := tell(mRules)
	w.u8(flags(collide, traffic))
	s.all(w.b, -1)
}

// drive moves the traffic round everybody who is on the expressway.
func (s *server) drive(dt float64) {
	if s.cfg.place != placeHighway || !s.cfg.traffic {
		return
	}
	var ds []driver
	var who []*seat
	for _, p := range s.seats {
		if p == nil || p.car == nil {
			continue
		}
		pos := p.car.pos.add(p.car.vel.mul(clamp(s.now-p.carAt+p.rtt/2, 0, .3)))
		p.hint = s.road.nearest(pos, p.hint, 30)
		if s.road.n[p.hint].p.sub(pos).length() > 60 { // put somewhere else, say on the starting grid
			p.hint = s.road.nearest(pos, -1, 0)
		}
		n := s.road.n[p.hint]
		at := s.road.at(n.s + pos.sub(n.p).dot(n.dir))
		if math.Abs(s.road.gap(at.s-p.along)) > 150 {
			p.surrounded = false
		}
		p.along = at.s
		who = append(who, p)
		ds = append(ds, driver{s: at.s, lat: pos.sub(at.p).dot(at.right), v: p.car.vel.dot(at.dir), hx: 2.25, hy: .92, solid: !p.car.ghost})
	}
	if len(ds) == 0 {
		return
	}
	if s.traffic == nil {
		s.traffic = &traffic{road: s.road}
	}
	// Those who arrive in the same moment have not seen the road yet, so only the others count as watching it
	var settled []driver
	for i, p := range who {
		if p.surrounded {
			settled = append(settled, ds[i])
		}
	}
	for i, p := range who {
		if !p.surrounded {
			p.surrounded = true
			s.traffic.clear(ds[i].s, ds[i].lat, 70, 50)
			s.traffic.fill(ds[i], settled)
			settled = append(settled, ds[i])
		}
	}
	s.traffic.step(dt, ds)
}

// sendCars tells one player about the traffic: close cars ten times a second, distant ones twice.
func (s *server) sendCars(p *seat) {
	if s.traffic == nil || p.car == nil || p.hint < 0 {
		return
	}
	at := s.road.n[p.hint].s
	var w *writer
	n := 0
	flush := func() {
		if n > 0 {
			w.b[18] = byte(n)
			s.send(p.addr, w.b)
			n = 0
		}
	}
	for i := range s.traffic.cars {
		c := &s.traffic.cars[i]
		d := s.road.gap(c.s - at)
		if !c.on || d > 990 || d < -290 || (math.Abs(d) >= 280 && !c.loose && (i+s.carTick)%5 != 0) {
			continue
		}
		if n == 0 {
			w = head(kTraffic)
			w.u32(p.token)
			w.u32(s.ms(s.now))
			w.u8(s.mapNo)
			w.b = append(w.b, 0, 0, 0, 0) // three spare bytes and the count
		}
		f := 0
		for bit, on := range []bool{c.dir > 0, c.loose, c.brake, c.blink > 0, c.blink < 0} {
			if on {
				f |= 1 << bit
			}
		}
		w.u16(i)
		w.u8(c.kind)
		w.u8(f)
		mm := int(c.s * 1000)
		w.u16(mm & 0xFFFF)
		w.u8(mm >> 16)
		w.q16(c.lat, 500)
		w.q16(c.v, 200)
		w.q16(c.latV, 500)
		w.q16(turn(c.yaw), 10000)
		w.q8(c.om, 25)
		if n++; n >= 70 {
			flush()
		}
	}
	flush()
}

func (s *server) sendStates() {
	for i, p := range s.seats {
		if p == nil {
			continue
		}
		p.sentSeq++
		w := head(kServer)
		w.u32(p.token)
		w.u32(p.sentSeq)
		w.u32(s.ms(s.now))
		w.u32(p.clientMs)
		w.u16(int(clamp((s.now-p.carAt)*1000, 0, 60000)))
		w.u8(s.mapNo)
		w.u8(0)
		at, n := len(w.b)-1, 0
		for j, o := range s.seats {
			if o == nil || i == j {
				continue
			}
			n++
			if o.car == nil || s.now-o.carAt > 2 {
				w.u8(j)
				w.u16(int(o.rtt * 1000))
				continue
			}
			w.u8(j | 128)
			w.u16(int(o.rtt * 1000))
			w.u32(o.carMs)
			w.b = append(w.b, o.car.raw[:]...)
		}
		w.b[at] = byte(n)
		p.ch.write(w, s.now, p.rtt, max(mtu, len(w.b)+200))
		s.send(p.addr, w.b)
	}
}

func (s *server) step(now float64) {
	dt := clamp(now-s.stepped, 0, .25)
	s.now, s.stepped = now, now
	s.hellos = math.Min(60, s.hellos+dt*40)
	for i, p := range s.seats {
		if p == nil {
			continue
		}
		p.pushes = math.Max(0, p.pushes-dt*30)
		p.bumps = math.Max(0, p.bumps-dt*8)
		p.talk = math.Max(0, p.talk-dt)
		if now-p.heard > s.cfg.silence {
			s.drop(i, "Connection lost")
		} else if p.ch.overflow {
			s.drop(i, "Connection too slow")
		}
	}
	for s.acc += dt; s.acc >= 1/60.0; s.acc -= 1 / 60.0 {
		s.drive(1 / 60.0)
	}
	if s.race.on && (s.race.endAt > 0 && now > s.race.endAt || int32(s.ms(now)-s.race.startMs) > int32(15*time.Minute/time.Millisecond)) {
		s.stopRace()
	}
	if now >= s.carsAt {
		s.carsAt = math.Max(s.carsAt+.1, now-.1)
		s.carTick++
		for _, p := range s.seats {
			if p != nil {
				s.sendCars(p)
			}
		}
	}
	if now >= s.sendAt {
		s.sendAt = math.Max(s.sendAt+sendEvery, now-sendEvery)
		s.sendStates()
	}
}
