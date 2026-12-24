package main

import (
	"math"
	"math/rand/v2"
	"slices"
)

// The expressway and its traffic. The same rules as Source/Driftr/Sim/Traffic.cpp, for several drivers at once.

type vec struct{ x, y, z float64 }

func (a vec) add(b vec) vec     { return vec{a.x + b.x, a.y + b.y, a.z + b.z} }
func (a vec) sub(b vec) vec     { return vec{a.x - b.x, a.y - b.y, a.z - b.z} }
func (a vec) mul(s float64) vec { return vec{a.x * s, a.y * s, a.z * s} }
func (a vec) dot(b vec) float64 { return a.x*b.x + a.y*b.y + a.z*b.z }
func (a vec) length() float64   { return math.Sqrt(a.dot(a)) }
func (a vec) unit() vec         { return a.mul(1 / math.Max(1e-9, a.length())) }
func clamp(v, a, b float64) float64 { // NaN becomes the lower end
	if v > b {
		return b
	}
	if v >= a {
		return v
	}
	return a
}

func turn(a float64) float64 {
	a = math.Mod(a+math.Pi, 2*math.Pi)
	if a < 0 {
		return a + math.Pi
	}
	return a - math.Pi
}

type node struct {
	p, dir, right vec
	s             float64
}

type course struct {
	n      []node
	length float64
}

func makeHighway() *course {
	const count = 1000
	c := &course{n: make([]node, count)}
	for i := range c.n {
		t := 2 * math.Pi * float64(i) / count
		r := 1250 + 180*math.Sin(2*t+.6) + 90*math.Sin(3*t)
		c.n[i].p = vec{math.Cos(t) * r, math.Sin(t) * r, 12 + 4.5*math.Sin(3*t+1) + 3.5*math.Sin(5*t)}
	}
	s := 0.0
	for i := range c.n {
		n := &c.n[i]
		n.dir = c.n[(i+1)%count].p.sub(c.n[(i+count-1)%count].p).unit()
		f := vec{n.dir.x, n.dir.y, 0}.unit()
		n.right = vec{-f.y, f.x, 0}
		if i > 0 {
			s += n.p.sub(c.n[i-1].p).length()
		}
		n.s = s
	}
	c.length = s + c.n[0].p.sub(c.n[count-1].p).length()
	return c
}

func (c *course) nearest(p vec, hint, window int) int {
	count := len(c.n)
	a, b := hint-window, hint+window
	if hint < 0 {
		a, b = 0, count-1
	}
	best, bd := 0, math.Inf(1)
	for j := a; j <= b; j++ {
		i := (j%count + count) % count
		d := c.n[i].p.sub(p)
		if q := d.x*d.x + d.y*d.y + d.z*d.z*4; q < bd {
			best, bd = i, q
		}
	}
	return best
}

func (c *course) wrap(s float64) float64 {
	if s >= c.length || s <= -c.length {
		s = math.Mod(s, c.length)
	}
	if s < 0 {
		s += c.length
	}
	return s
}

// gap is the shortest way round from one place to another, negative when behind.
func (c *course) gap(d float64) float64 {
	if d >= c.length || d <= -c.length {
		d = math.Mod(d, c.length)
	}
	if d > c.length/2 {
		return d - c.length
	}
	if d < -c.length/2 {
		return d + c.length
	}
	return d
}

func (c *course) at(s float64) node {
	s = c.wrap(s)
	lo, hi := 0, len(c.n)-1
	for lo < hi {
		m := (lo + hi + 1) / 2
		if c.n[m].s <= s {
			lo = m
		} else {
			hi = m - 1
		}
	}
	a, b := c.n[lo], c.n[(lo+1)%len(c.n)]
	t := clamp((s-a.s)/math.Max(1e-6, b.p.sub(a.p).length()), 0, 1)
	mix := func(p, q vec) vec { return p.add(q.sub(p).mul(t)) }
	return node{p: mix(a.p, b.p), dir: mix(a.dir, b.dir).unit(), right: mix(a.right, b.right).unit(), s: s}
}

// Lateral positions in metres from the centre of the players' carriageway
var lanes = [4]float64{-5.4, -1.8, 1.8, 5.4}

const (
	median    = -8.6
	edgeLeft  = -8.2
	edgeRight = 10.8
	ahead     = 960.0
	behind    = 260.0
	ownWay    = 64 // cars round one driver, each way
	otherWay  = 46
)

func mirror(lat float64) float64 { return 2*median - lat }

type model struct {
	hx, hy, mass float64
	heavy        bool
}

// Sizes of the models the game builds, in its order
var models = []model{
	{2.223, .875, 1240, false}, {2.252, .895, 1380, false}, {2.38, .885, 1480, false}, {2.055, .86, 1060, false}, {2.09, .82, 940, false},
	{2.298, .91, 1530, false}, {2.38, .885, 1480, false}, {2.143, .89, 1270, false}, {2.252, .895, 1380, false}, {2.66, .98, 2100, false},
	{4.12, 1.27, 7500, true}, {2.66, .98, 2100, false}, {7.82, 1.27, 21000, true}, {5.95, 1.27, 12500, true}, {7.82, 1.27, 21000, true},
}

type driver struct {
	s, lat, v, hx, hy float64
	solid             bool
}

type car struct {
	kind, dir, lane, blink           int
	on, loose, brake                 bool
	s, lat, v, want, acc, latV, cool float64
	blinkT, looseT, yaw, om          float64
	pos, vel                         vec
}

func (c *car) model() *model { return &models[c.kind] }

// lateral position of a lane as this car's side of the road sees it
func (c *car) laneAt(lane int) float64 {
	if c.dir > 0 {
		return lanes[lane]
	}
	return mirror(lanes[lane])
}

type traffic struct {
	road *course
	cars []car
}

func (t *traffic) grow(n int) {
	for i := len(t.cars); i < n; i++ {
		q := car{kind: i % len(models), dir: 1}
		if i%(ownWay+otherWay) >= ownWay {
			q.dir = -1
		}
		if (i/len(models))%2 == 1 {
			for k := 0; k < len(models) && models[q.kind].heavy; k++ {
				q.kind = (q.kind + 4) % len(models)
			}
		}
		t.cars = append(t.cars, q)
	}
}

// fill puts traffic round a driver who has just arrived, but not in plain sight of the others.
func (t *traffic) fill(d driver, others []driver) {
	t.grow((ownWay + otherWay) * min(len(others)+1, 4))
	room := map[int]int{1: ownWay, -1: otherWay}
	for i := range t.cars {
		c := &t.cars[i]
		if g := t.road.gap(c.s - d.s); c.on && g < ahead && g > -behind {
			room[c.dir]--
		}
	}
	for i := range t.cars {
		c := &t.cars[i]
		for k := 0; k < 30 && !c.on && room[c.dir] > 0; k++ {
			ds := -behind + 20 + rand.Float64()*(ahead+behind-40)
			if (c.dir > 0 && ds > -130 && ds < 70) || t.seen(d.s+ds, others) {
				continue
			}
			if t.spawn(c, ds, d); c.on {
				room[c.dir]--
			}
		}
	}
}

func (t *traffic) seen(s float64, by []driver) bool {
	for _, o := range by {
		if g := t.road.gap(s - o.s); g > -behind+60 && g < 600 {
			return true
		}
	}
	return false
}

// clear makes room for a car that is about to appear.
func (t *traffic) clear(s, lat, front, back float64) {
	for i := range t.cars {
		c := &t.cars[i]
		if d := t.road.gap(c.s - s); c.on && math.Abs(c.lat-lat) < 3.4 && d < front && d > -back {
			c.on = false
		}
	}
}

func (t *traffic) free(c *car, s, lat, front, back float64) bool {
	for i := range t.cars {
		o := &t.cars[i]
		if o == c || !o.on || (o.dir != c.dir && !o.loose) {
			continue
		}
		a, b := c.model(), o.model()
		heading := o.dir == c.dir && !o.loose && math.Abs(o.laneAt(o.lane)-lat) < 1
		if math.Abs(o.lat-lat) > a.hy+b.hy+.5 && !heading {
			continue
		}
		d := t.road.gap(o.s-s) * float64(c.dir)
		g := math.Abs(d) - a.hx - b.hx
		if d > 0 && g < front+math.Max(0, c.v-o.v)*2.5 || d <= 0 && g < back+math.Max(0, o.v-c.v)*2.5 {
			return false
		}
	}
	return true
}

func (t *traffic) pose(c *car) {
	n := t.road.at(c.s)
	dir := float64(c.dir)
	d := n.dir.mul(dir)
	c.pos = n.p.add(n.right.mul(c.lat))
	c.vel = d.mul(c.v).add(n.right.mul(c.latV))
	c.yaw = math.Atan2(d.y, d.x) + math.Atan2(c.latV*dir, math.Max(4, c.v))
	c.om = 0
}

func (t *traffic) spawn(c *car, ds float64, d driver) {
	speeds := [4]float64{38, 34, 29, 25}
	lane := rand.IntN(4)
	want := speeds[lane]
	if c.model().heavy {
		lane = 2 + rand.IntN(2)
		want = 23.5
	}
	want += (rand.Float64() - .5) * 4
	*c = car{kind: c.kind, dir: c.dir, lane: lane, want: want, v: want, cool: 2 + rand.Float64()*8}
	s, lat := t.road.wrap(d.s+ds), c.laneAt(lane)
	if !t.free(c, s, lat, 16, 16) {
		return
	}
	c.on, c.s, c.lat = true, s, lat
	t.pose(c)
}

func (c *car) invMass(p vec, nx, ny float64) float64 {
	m := c.model()
	inertia := m.mass * (m.hx*m.hx + m.hy*m.hy) / 3
	r := (p.x-c.pos.x)*ny - (p.y-c.pos.y)*nx
	return 1/m.mass + r*r/inertia
}

func (c *car) push(p vec, jx, jy float64) {
	m := c.model()
	inertia := m.mass * (m.hx*m.hx + m.hy*m.hy) / 3
	c.vel.x += jx / m.mass
	c.vel.y += jy / m.mass
	c.om = clamp(c.om+((p.x-c.pos.x)*jy-(p.y-c.pos.y)*jx)/inertia, -5, 5)
	if !c.loose {
		c.looseT = 0
	}
	c.loose, c.blink = true, 0
}

// slide moves a car knocked off its line: it scrubs to a halt, or gathers itself up after a mere nudge.
func (t *traffic) slide(c *car, dt float64) {
	m := c.model()
	c.looseT += dt
	fx, fy := math.Cos(c.yaw), math.Sin(c.yaw)
	vf, vl := c.vel.x*fx+c.vel.y*fy, -c.vel.x*fy+c.vel.y*fx
	if a := math.Hypot(vf, vl); a > .01 {
		grip := 3.5
		if math.Abs(vl) > 2 {
			grip = 5
		}
		vf -= vf / a * math.Min(math.Abs(vf), grip*dt)
		vl -= vl / a * math.Min(math.Abs(vl), 7.5*dt)
		if math.Abs(vl) < 2.5 {
			vl *= math.Exp(-3 * dt)
		}
	}
	straighten := .02
	if m.heavy {
		straighten = .010
	}
	c.om += (-c.om*.9 - vl*vf*straighten) * dt
	if math.Abs(c.om) > .001 {
		c.om -= math.Copysign(math.Min(math.Abs(c.om), .9*dt), c.om)
	}
	c.vel.x, c.vel.y = vf*fx-vl*fy, vf*fy+vl*fx
	c.yaw += c.om * dt
	c.pos = c.pos.add(vec{c.vel.x, c.vel.y, 0}.mul(dt))
	n := t.road.n[t.road.nearest(c.pos, int(c.s/t.road.length*float64(len(t.road.n))), 8)]
	r := c.pos.sub(n.p)
	c.s = t.road.wrap(n.s + r.x*n.dir.x + r.y*n.dir.y)
	q := t.road.at(c.s)
	c.lat = c.pos.sub(q.p).dot(q.right)
	c.pos.z = q.p.z
	yaw := math.Atan2(q.dir.y, q.dir.x)
	e := math.Abs(math.Sin(c.yaw - yaw))
	ey := m.hy*math.Sqrt(math.Max(0, 1-e*e)) + m.hx*e
	lo, hi := edgeLeft, edgeRight
	if c.dir < 0 {
		lo, hi = mirror(edgeRight), mirror(edgeLeft)
	}
	out := 0.0
	if c.lat-ey < lo {
		out = lo - (c.lat - ey)
	} else if c.lat+ey > hi {
		out = hi - (c.lat + ey)
	}
	if out != 0 {
		c.pos = c.pos.add(q.right.mul(out))
		c.lat += out
		if vn := c.vel.dot(q.right); vn*out < 0 {
			c.vel = c.vel.add(q.right.mul(-1.25 * vn)).mul(.97)
			c.om *= .5
		}
	}
	c.v = (c.vel.x*q.dir.x + c.vel.y*q.dir.y) * float64(c.dir)
	c.latV = c.vel.dot(q.right)
	c.brake = true
	if c.dir < 0 {
		yaw += math.Pi
	}
	if c.looseT > .8 && c.v > 9 && math.Abs(turn(c.yaw-yaw)) < .14 && math.Abs(c.om) < .25 && math.Abs(c.latV) < 1.5 {
		c.loose, c.cool = false, 3
		for i := range lanes {
			if math.Abs(c.laneAt(i)-c.lat) < math.Abs(c.laneAt(c.lane)-c.lat) {
				c.lane = i
			}
		}
	}
}

// refill brings a parked car back on the road, out of everybody's sight and no thicker than for a lone driver.
func (t *traffic) refill(c *car, ds []driver) {
	d := ds[rand.IntN(len(ds))]
	at := -behind + 15 + rand.Float64()*40
	if c.dir < 0 || d.v > 25 || rand.Float64() < .5 {
		at = ahead - 20 - rand.Float64()*90
	}
	if t.seen(d.s+at, slices.DeleteFunc(slices.Clone(ds), func(o driver) bool { return o == d })) {
		return
	}
	near, limit := 0, ownWay
	if c.dir < 0 {
		limit = otherWay
	}
	for i := range t.cars {
		o := &t.cars[i]
		if g := t.road.gap(o.s - d.s); o.on && o.dir == c.dir && g < ahead && g > -behind {
			near++
		}
	}
	if near < limit {
		t.spawn(c, at, d)
	}
}

// steer follows whoever is in front, drivers included, and changes lanes with a warning.
func (t *traffic) steer(c *car, ds []driver, dt float64) {
	m := c.model()
	dir := float64(c.dir)
	goal := c.laneAt(c.lane)
	gap, lead := 1e9, 0.0
	see := func(s, lat, to, hx, hy, v float64) {
		d := t.road.gap(s-c.s) * dir
		w := hy + m.hy + .25
		if d <= 0 || d > 190 || (math.Abs(lat-c.lat) > w && math.Abs(lat-goal) > w && math.Abs(to-c.lat) > w) {
			return
		}
		if g := d - hx - m.hx; g < gap {
			gap, lead = g, v
		}
	}
	for i := range t.cars {
		o := &t.cars[i]
		if o == c || !o.on || (o.dir != c.dir && !o.loose) {
			continue
		}
		if d := t.road.gap(o.s-c.s) * dir; d <= 0 || d > 190 {
			continue // most of them, so this comes before the rest
		}
		u := o.model()
		ey, to := u.hy, o.lat
		if o.loose {
			ey += (u.hx - u.hy) * math.Abs(math.Sin(o.yaw-c.yaw))
		} else {
			to = o.laneAt(o.lane)
		}
		see(o.s, o.lat, to, u.hx, ey, math.Max(0, o.v))
	}
	if c.dir > 0 {
		for _, d := range ds {
			if d.solid {
				see(d.s, d.lat, d.lat, d.hx, d.hy, math.Max(0, d.v))
			}
		}
	}
	pull, brake := 1.6, -8.5
	if m.heavy {
		pull, brake = .8, -6.5
	}
	a := pull * (1 - math.Pow(c.v/math.Max(1, c.want), 4))
	if gap < 1e8 {
		q := math.Max(0, 3+c.v+c.v*(c.v-lead)/(2*math.Sqrt(1.6*3))) / math.Max(.5, gap)
		a -= 1.6 * q * q
	}
	c.acc += (clamp(a, brake, 2) - c.acc) * math.Min(1, dt*8)
	c.v = math.Max(0, c.v+c.acc*dt)
	c.brake = c.acc < -1 || c.v < .5

	c.cool -= dt
	switch {
	case c.blinkT > 0:
		if c.blinkT -= dt; c.blinkT <= 0 {
			y := c.laneAt(c.lane + c.blink)
			ok := t.free(c, c.s, y, 8, 8)
			for _, d := range ds {
				if c.dir < 0 || !d.solid || math.Abs(d.lat-y) > 2.6 {
					continue
				}
				q := t.road.gap(d.s - c.s)
				g := math.Abs(q) - m.hx - d.hx
				if q > 0 && g <= 12+math.Max(0, c.v-d.v)*3 || q <= 0 && g <= 8+math.Max(0, d.v-c.v)*2 {
					ok = false
				}
			}
			if ok {
				c.lane += c.blink
			} else {
				c.blink, c.cool = 0, 2
			}
		}
	case c.blink != 0 && c.dir > 0 && math.Abs(goal-c.lat) > 1.2:
		// Somebody is there after all: back out
		for _, d := range ds {
			if d.solid && math.Abs(d.lat-goal) < 2.7 && math.Abs(t.road.gap(d.s-c.s)) < m.hx+d.hx+6+math.Max(0, d.v-c.v)*.8 && t.free(c, c.s, lanes[c.lane-c.blink], 3, 3) {
				c.lane -= c.blink
				c.blink, c.cool = 0, 5
				break
			}
		}
	case c.blink == 0 && c.cool <= 0 && c.v > 6:
		slow, first := gap < 55 && lead < c.want-2, 0
		if m.heavy {
			first = 2
		}
		if slow && c.lane > first {
			c.blink, c.blinkT = -1, 1.1
		} else if (slow || rand.Float64() < .15) && c.lane < 3 {
			c.blink, c.blinkT = 1, 1.1
		}
		c.cool = 6 + rand.Float64()*12
	}
	e := c.laneAt(c.lane) - c.lat
	c.latV += (clamp(e*1.1, -1.5, 1.5)*math.Min(1, c.v/8) - c.latV) * math.Min(1, dt*3)
	c.lat += c.latV * dt
	if c.blink != 0 && c.blinkT <= 0 && math.Abs(e) < .25 {
		c.blink = 0
	}
	c.s = t.road.wrap(c.s + dir*c.v*dt)
	t.pose(c)
}

func (t *traffic) step(dt float64, ds []driver) {
	if len(ds) == 0 {
		return
	}
	t.grow((ownWay + otherWay) * min(len(ds), 4))
	for i := range t.cars {
		c := &t.cars[i]
		switch {
		case !c.on:
			if rand.Float64() < dt*6 {
				t.refill(c, ds)
			}
		case c.loose:
			t.slide(c, dt)
		default:
			t.steer(c, ds, dt)
		}
	}
	t.pileUps()
	for i := range t.cars {
		c := &t.cars[i]
		keep := false
		for _, d := range ds {
			g := t.road.gap(c.s - d.s)
			keep = keep || g <= ahead && g >= -behind
		}
		c.on = c.on && keep
	}
}

// pileUps lets a car that is out of control take others with it.
func (t *traffic) pileUps() {
	for i := range t.cars {
		a := &t.cars[i]
		if !a.on || !a.loose {
			continue
		}
		for j := range t.cars {
			b := &t.cars[j]
			if i == j || !b.on || (b.loose && j < i) {
				continue
			}
			if d := a.pos.sub(b.pos); d.x*d.x+d.y*d.y > 260 {
				continue
			}
			n, p, depth, hit := overlap(a, b)
			if !hit {
				continue
			}
			ma, mb := 1/a.model().mass, 1/b.model().mass
			k := ma / (ma + mb)
			a.pos = a.pos.add(n.mul(depth * k))
			b.pos = b.pos.add(n.mul(-depth * (1 - k)))
			va := vec{a.vel.x - a.om*(p.y-a.pos.y), a.vel.y + a.om*(p.x-a.pos.x), 0}
			vb := vec{b.vel.x - b.om*(p.y-b.pos.y), b.vel.y + b.om*(p.x-b.pos.x), 0}
			vn := va.sub(vb).dot(n)
			if vn >= 0 {
				if !b.loose && depth > .05 {
					b.push(p, 0, 0)
				}
				continue
			}
			f := -1.2 * vn / (a.invMass(p, n.x, n.y) + b.invMass(p, n.x, n.y))
			a.push(p, n.x*f, n.y*f)
			b.push(p, -n.x*f, -n.y*f)
		}
	}
}

// overlap tests two cars as boxes. n pushes a out of b, p is where they touch.
func overlap(a, b *car) (n, p vec, depth float64, hit bool) {
	type box struct{ x, y, c, s, hx, hy float64 }
	mk := func(c *car) box {
		return box{c.pos.x, c.pos.y, math.Cos(c.yaw), math.Sin(c.yaw), c.model().hx, c.model().hy}
	}
	reach := func(q box, x, y float64) float64 {
		return q.hx*math.Abs(q.c*x+q.s*y) + q.hy*math.Abs(-q.s*x+q.c*y)
	}
	A, B := mk(a), mk(b)
	depth = 1e9
	for _, x := range [4][2]float64{{A.c, A.s}, {-A.s, A.c}, {B.c, B.s}, {-B.s, B.c}} {
		d := (A.x-B.x)*x[0] + (A.y-B.y)*x[1]
		q := reach(A, x[0], x[1]) + reach(B, x[0], x[1]) - math.Abs(d)
		if q <= 0 {
			return n, p, 0, false
		}
		if q < depth {
			g := 1.0
			if d < 0 {
				g = -1
			}
			depth, n = q, vec{x[0] * g, x[1] * g, 0}
		}
	}
	k := 0.0
	corners := func(q, in box) {
		for i := 0; i < 4; i++ {
			lx, ly := q.hx, q.hy
			if i&1 == 0 {
				lx = -lx
			}
			if i&2 == 0 {
				ly = -ly
			}
			x, y := q.x+q.c*lx-q.s*ly, q.y+q.s*lx+q.c*ly
			ux, uy := x-in.x, y-in.y
			if math.Abs(ux*in.c+uy*in.s) <= in.hx+.02 && math.Abs(-ux*in.s+uy*in.c) <= in.hy+.02 {
				p.x += x
				p.y += y
				k++
			}
		}
	}
	corners(A, B)
	corners(B, A)
	if k > 0 {
		p = p.mul(1 / k)
	} else {
		r := reach(A, n.x, n.y)
		p = vec{A.x - n.x*r, A.y - n.y*r, 0}
	}
	return n, p, depth, true
}
