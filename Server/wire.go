package main

import (
	"encoding/binary"
	"math"
	"strings"
)

// The packet format. The other half lives in Source/Driftr/Net/DriftNet.cpp and must match byte for byte.
const (
	magic      = 0x54465244
	protocol   = 5
	padTo      = 120 // questions are longer than answers, so the server is no use for flooding others
	mtu        = 1200
	maxPlayers = 12
	stateSize  = 63
)

const (
	kQuery = iota + 1
	kInfo
	kHello
	kChallenge
	kJoin
	kDeny
	kWelcome
	kClient
	kServer
	kTraffic
	kBye
	kLobbies
	kLobbyList
)

const (
	mWho = iota + 1
	mLeft
	mSay
	mMap
	mRace
	mRaceOver
	mFinish
	mBump
	mLead
	mPush
	mKick
	mStart
	mStop
	mRules
)

type writer struct{ b []byte }

func (w *writer) u8(v int)     { w.b = append(w.b, byte(v)) }
func (w *writer) u16(v int)    { w.b = binary.LittleEndian.AppendUint16(w.b, uint16(v)) }
func (w *writer) u32(v uint32) { w.b = binary.LittleEndian.AppendUint32(w.b, v) }
func (w *writer) u64(v uint64) { w.b = binary.LittleEndian.AppendUint64(w.b, v) }
func (w *writer) f32(v float64) {
	w.u32(math.Float32bits(float32(v)))
}
func (w *writer) q16(v, scale float64) { w.u16(int(int16(math.Round(clamp(v*scale, -32767, 32767))))) }
func (w *writer) q8(v, scale float64)  { w.u8(int(int8(math.Round(clamp(v*scale, -127, 127))))) }
func (w *writer) str(s string, limit int) {
	if len(s) > limit {
		s = s[:limit]
	}
	w.u8(len(s))
	w.b = append(w.b, s...)
}

func head(kind int) *writer {
	w := &writer{}
	w.u32(magic)
	w.u8(protocol)
	w.u8(kind)
	return w
}

func tell(msg int) *writer { return &writer{b: []byte{byte(msg)}} }

// reader checks every read. After the first bad one, bad is true and all values read as zero.
type reader struct {
	b   []byte
	bad bool
}

func (r *reader) take(n int) []byte {
	if r.bad || n < 0 || len(r.b) < n {
		r.bad = true
		return nil
	}
	p := r.b[:n]
	r.b = r.b[n:]
	return p
}

func (r *reader) u8() int {
	if p := r.take(1); p != nil {
		return int(p[0])
	}
	return 0
}

func (r *reader) u16() int {
	if p := r.take(2); p != nil {
		return int(binary.LittleEndian.Uint16(p))
	}
	return 0
}

func (r *reader) u32() uint32 {
	if p := r.take(4); p != nil {
		return binary.LittleEndian.Uint32(p)
	}
	return 0
}

func (r *reader) u64() uint64 {
	if p := r.take(8); p != nil {
		return binary.LittleEndian.Uint64(p)
	}
	return 0
}

func (r *reader) f32() float64 {
	v := float64(math.Float32frombits(r.u32()))
	if math.IsNaN(v) || math.IsInf(v, 0) {
		r.bad = true
		return 0
	}
	return v
}

func (r *reader) q16(scale float64) float64 { return float64(int16(r.u16())) / scale }

func (r *reader) str(limit int) string {
	n := r.u8()
	if n > limit {
		r.bad = true
		return ""
	}
	return string(r.take(n))
}

// cleanText keeps printable Latin, Greek and Cyrillic, so names cannot hide or reorder text.
func cleanText(s string, limit int) string {
	var o strings.Builder
	n := 0
	for _, c := range s {
		if n >= limit {
			break
		}
		if (c >= 32 && c < 127) || (c >= 0xA1 && c <= 0x24F) || (c >= 0x370 && c <= 0x52F) {
			o.WriteRune(c)
			n++
		}
	}
	return strings.Trim(o.String(), " ")
}

type identity struct {
	name string
	car  int
	look [13]byte
}

func (id *identity) put(w *writer) {
	w.str(id.name, 40)
	w.u8(id.car)
	w.b = append(w.b, id.look[:]...)
}

func readIdentity(r *reader) identity {
	id := identity{name: cleanText(r.str(40), 16)}
	if id.name == "" {
		id.name = "DRIVER"
	}
	id.car = r.u8()
	copy(id.look[:], r.take(13))
	return id
}

// carState is passed on to the other players as it came. The server reads only what it needs itself.
type carState struct {
	raw      [stateSize]byte
	pos, vel vec
	ghost    bool
	mapNo    int
	score    uint32
}

func readState(r *reader) (c carState, ok bool) {
	raw := r.take(stateSize)
	if raw == nil {
		return c, false
	}
	copy(c.raw[:], raw)
	q := reader{b: raw}
	c.pos = vec{q.f32(), q.f32(), q.f32()}
	n := 0.0
	for i := 0; i < 4; i++ {
		v := q.q16(32767)
		n += v * v
	}
	c.vel = vec{q.q16(200), q.q16(200), q.q16(200)}
	c.ghost = raw[54]&2 != 0
	c.mapNo = int(raw[55])
	c.score = binary.LittleEndian.Uint32(raw[59:])
	ok = !q.bad && n > .25 && math.Abs(c.pos.x) <= 20000 && math.Abs(c.pos.y) <= 20000 && math.Abs(c.pos.z) <= 5000
	return c, ok
}

// channel carries messages that must arrive, in order. They ride along with the regular packets until confirmed.
type channel struct {
	out        []message
	next, seen uint16
	overflow   bool
}

type message struct {
	seq  uint16
	at   float64
	sent bool
	data []byte
}

func (c *channel) send(m []byte) {
	if len(c.out) >= 400 {
		c.overflow = true
		return
	}
	c.next++
	c.out = append(c.out, message{seq: c.next, data: m})
}

func (c *channel) write(w *writer, now, rtt float64, room int) {
	w.u16(int(c.seen))
	at := len(w.b)
	w.u8(0)
	n := 0
	again := clamp(rtt*1.25, .05, .5)
	for i := range c.out {
		m := &c.out[i]
		if n >= 60 || i > 200 {
			break
		}
		if m.sent && now-m.at < again {
			continue
		}
		if len(w.b)+len(m.data)+4 > room {
			break
		}
		w.u16(int(m.seq))
		w.u16(len(m.data))
		w.b = append(w.b, m.data...)
		m.at, m.sent = now, true
		n++
	}
	w.b[at] = byte(n)
}

func (c *channel) read(r *reader, fn func(*reader)) {
	ack := uint16(r.u16())
	n := r.u8()
	if r.bad {
		return
	}
	for len(c.out) > 0 && c.out[0].sent && int16(ack-c.out[0].seq) >= 0 {
		c.out = c.out[1:]
	}
	for i := 0; i < n; i++ {
		seq := uint16(r.u16())
		data := r.take(r.u16())
		if r.bad {
			return
		}
		if seq != c.seen+1 {
			continue
		}
		c.seen = seq
		fn(&reader{b: data})
	}
}
