package main

import (
	"math"
	"math/rand/v2"
	"net/netip"
	"testing"
)

// Two minutes of traffic round four drivers, with cars knocked about now and then.
func TestTraffic(t *testing.T) {
	road := makeHighway()
	if math.Abs(road.length-8000) > 1500 {
		t.Fatalf("road is %.0f m long", road.length)
	}
	ds := []driver{{s: 100, lat: 1.8, v: 40, hx: 2.25, hy: .92, solid: true}, {s: 130, lat: 1.8, v: 40, hx: 2.25, hy: .92, solid: true}, {s: 4000, lat: 9, hx: 2.25, hy: .92, solid: true}, {s: 6000, lat: -5.4, v: 60, hx: 2.25, hy: .92, solid: false}}
	tr := &traffic{road: road}
	for i, d := range ds {
		tr.fill(d, ds[:i])
	}
	calm := 0.0
	for i := 0; i < 60*120; i++ {
		for k := range ds {
			ds[k].s = road.wrap(ds[k].s + ds[k].v/60)
		}
		if i > 3600 && i%600 == 0 {
			for k := 0; k < len(tr.cars); k += 9 {
				if c := &tr.cars[k]; c.on {
					c.push(c.pos.add(vec{1, .5, 0}), c.model().mass*9, c.model().mass*6)
				}
			}
		}
		was := make([]vec, len(tr.cars))
		on := make([]bool, len(tr.cars))
		for k := range tr.cars {
			was[k], on[k] = tr.cars[k].pos, tr.cars[k].on
		}
		tr.step(1/60.0, ds)
		for k := range was {
			c := &tr.cars[k]
			if !c.on {
				continue
			}
			if math.IsNaN(c.pos.x+c.v+c.yaw+c.lat+c.om) || c.lat < mirror(edgeRight)-.5 || c.lat > edgeRight+.5 {
				t.Fatalf("car %d is off the road: %+v", k, *c)
			}
			if d := c.pos.sub(was[k]).length(); on[k] && d > 2.5 {
				t.Fatalf("car %d jumped %.1f m", k, d)
			}
			if !on[k] {
				for q, d := range ds {
					if g := math.Abs(road.gap(c.s - d.s)); g < 180 && i > 0 {
						t.Fatalf("car %d appeared %.0f m from driver %d", k, g, q)
					}
				}
			}
			if i < 3600 {
				for j := 0; j < k; j++ {
					if o := &tr.cars[j]; o.on {
						if _, _, depth, hit := overlap(c, o); hit {
							calm = math.Max(calm, depth)
						}
					}
				}
			}
		}
	}
	if calm > .05 {
		t.Errorf("cars drive into each other, %.2f m deep", calm)
	}
	for q, d := range ds {
		near := 0
		for k := range tr.cars {
			if g := road.gap(tr.cars[k].s - d.s); tr.cars[k].on && g < ahead && g > -behind {
				near++
			}
		}
		t.Logf("driver %d has %d cars around", q, near)
		if near < 60 || near > 170 {
			t.Errorf("driver %d has %d cars around", q, near)
		}
	}
}

func BenchmarkStep(b *testing.B) {
	ds := []driver{{s: 100, v: 40, hx: 2.25, hy: .92}, {s: 3000, v: 40, hx: 2.25, hy: .92}, {s: 6000, v: 40, hx: 2.25, hy: .92}}
	tr := &traffic{road: makeHighway()}
	tr.fill(ds[0], nil)
	for b.Loop() {
		tr.step(1/60.0, ds)
	}
}

func FuzzPacket(f *testing.F) {
	a := netip.MustParseAddrPort("127.0.0.1:5000")
	s := newServer(config{max: 4, place: placeHighway, traffic: true, collide: true}, func(netip.AddrPort, []byte) {}, func(string, ...any) {})
	s.step(1)
	join := head(kJoin)
	join.u32(7)
	join.u64(s.cookie(a, 7))
	(&identity{name: "A"}).put(join)
	join.str("", 9)
	join.u64(0)
	for len(join.b) < padTo {
		join.u8(0)
	}
	s.packet(a, join.b)
	if s.count() != 1 {
		f.Fatal("could not join")
	}
	now := 1.0
	f.Add(uint8(mPush), []byte{1, 0, 0, 0, 0, 0})
	f.Add(uint8(mSay), []byte{2, 65, 66})
	f.Add(uint8(mFinish), []byte{1, 0, 9, 9, 0, 0})
	f.Fuzz(func(t *testing.T, msg uint8, body []byte) {
		if s.count() == 0 {
			s.packet(a, join.b)
		}
		p := s.seats[0]
		w := head(kClient)
		w.u32(p.token)
		w.u32(p.seq + 1)
		w.u32(5)
		w.u16(50)
		if msg&128 != 0 {
			w.b = append(w.b, body...)
		} else {
			n := road0
			w.u8(1)
			w.f32(n.x)
			w.f32(n.y)
			w.f32(n.z)
			w.b = append(w.b, 0, 0, 0, 0, 0, 0, 0xFF, 0x7F)
			w.b = append(w.b, make([]byte, stateSize-20)...)
			w.b[len(w.b)-stateSize+55] = byte(s.mapNo)
			w.u16(0)
			w.u8(1)
			w.u16(int(p.ch.seen) + 1)
			w.u16(len(body) + 1)
			w.u8(int(msg))
			w.b = append(w.b, body...)
		}
		s.packet(a, w.b)
		s.packet(a, body)
		now += .02 + rand.Float64()*.01
		s.step(now)
	})
}

var road0 = makeHighway().n[10].p

// TestArrivals: the road ahead is never empty, neither for players who arrive together nor for one who is put elsewhere.
func TestArrivals(t *testing.T) {
	for try := 0; try < 40; try++ {
		s := &server{road: makeHighway()}
		s.cfg.place, s.cfg.traffic = placeHighway, true
		put := func(p *seat, at float64) {
			n := s.road.at(at)
			p.car = &carState{pos: n.p.add(n.right.mul(1.8)), vel: n.dir.mul(30)}
			p.carAt = s.now
		}
		full := func(when string) {
			t.Helper()
			for i, p := range s.seats {
				if p == nil {
					continue
				}
				ahead := 0
				for k := range s.traffic.cars {
					if c := &s.traffic.cars[k]; c.on && c.dir > 0 {
						if g := s.road.gap(c.s - p.along); g > 0 && g < 400 {
							ahead++
						}
					}
				}
				if ahead < 5 {
					t.Fatalf("%s: player %d has %d cars in the next 400 m", when, i, ahead)
				}
			}
		}
		for i := 0; i < 3; i++ {
			s.seats[i] = &seat{hint: -1}
			put(s.seats[i], 100+30*float64(i))
		}
		s.drive(1 / 60.0)
		full("arriving together")
		put(s.seats[1], 4000)
		s.drive(1 / 60.0)
		full("put elsewhere")
		for i := 0; i < 3; i++ {
			put(s.seats[i], 6000+8*float64(i))
		}
		s.drive(1 / 60.0)
		full("on the grid")
	}
}
