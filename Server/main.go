// DriftrServer hosts online games of DRIFTR: as many lobbies as players open, all on one port. With -single it is
// one game with the map, code and rules given here, which is how the game itself starts it. Run it with -h for its options.
package main

import (
	"bufio"
	"errors"
	"flag"
	"fmt"
	"log"
	"net"
	"net/netip"
	"os"
	"os/signal"
	"slices"
	"strconv"
	"strings"
	"syscall"
	"time"
)

const help = `commands:
  players                     who is here
  map PLACE [MOOD]            touge city docks highway circuit snow airfield biedronka / sunset midnight clear storm snow
  race, stop                  start or call off a race
  say TEXT                    write to everybody
  kick NUMBER                 remove a player
  collisions on|off
  traffic on|off
  quit`

type packet struct {
	from netip.AddrPort
	data []byte
}

func main() {
	log.SetFlags(log.Ltime)
	single := flag.Bool("single", false, "one game instead of lobbies. The options from -name to -traffic are for this")
	lobbies := flag.Int("lobbies", 50, "most lobbies open at once")
	port := flag.Int("port", 7777, "UDP port. Open this one in your router for games over the internet")
	web := flag.Int("web", -1, "TCP port of the browser version. 0 turns it off, otherwise the same number as -port")
	webDir := flag.String("webdir", "", "serve the browser version from this folder instead, for working on it")
	name := flag.String("name", "DRIFTR SERVER", "name shown in the list of games")
	code := flag.String("code", "", "join code. Empty lets anybody in")
	limit := flag.Int("max", 8, "most players, up to 12")
	place := flag.String("map", "touge", "touge, city, docks, highway, circuit, snow, airfield or biedronka")
	mood := flag.String("mood", "sunset", "sunset, midnight, clear, storm or snow")
	collide := flag.Bool("collisions", true, "cars can hit each other")
	traffic := flag.Bool("traffic", true, "traffic on the expressway")
	admin := flag.Uint64("admin", 0, "key of the player who leads, used by the game")
	parent := flag.Int("parent", 0, "stop when the program with this number ends, used by the game")
	silence := flag.Float64("silence", 25, "seconds without a word before a player counts as gone")
	flag.Parse()
	*single = *single || *parent != 0
	p, m := slices.Index(placeIDs, *place), slices.Index(moodIDs, *mood)
	if p < 0 || m < 0 {
		log.Fatalf("unknown map or mood: %s %s", *place, *mood)
	}
	conn, err := net.ListenUDP("udp4", &net.UDPAddr{Port: *port})
	if err != nil {
		log.Fatalf("cannot use port %d: %v", *port, err)
	}
	conn.SetReadBuffer(1 << 20)
	conn.SetWriteBuffer(1 << 20)

	packets := make(chan packet, 4096)
	browsers := newGateway(packets)
	send := func(to netip.AddrPort, b []byte) {
		if to.Addr().Is4() {
			conn.WriteToUDPAddrPort(b, to)
		} else {
			browsers.send(to, b)
		}
	}
	var g game
	hall := "Lobbies are"
	if *single {
		s := newServer(config{name: *name, code: *code, max: *limit, place: p, mood: m, collide: *collide, traffic: *traffic, admin: *admin, silence: *silence}, send, log.Printf)
		hall = s.cfg.name + " is"
		g = alone{s}
	} else {
		log.SetFlags(log.LstdFlags)
		g = newHub(max(*lobbies, 1), *silence, send, log.Printf)
	}
	go receive(conn, packets)
	quit := make(chan string, 4)
	if *parent != 0 {
		go func() {
			if proc, err := os.FindProcess(*parent); err == nil {
				proc.Wait()
			}
			quit <- "the game closed"
		}()
	}
	interrupt := make(chan os.Signal, 1)
	signal.Notify(interrupt, os.Interrupt, syscall.SIGTERM)
	lines := make(chan string)
	go func() {
		for in := bufio.NewScanner(os.Stdin); in.Scan(); {
			lines <- in.Text()
		}
	}()

	log.Printf("%s open on UDP port %d. This computer's addresses:", hall, *port)
	for _, a := range addresses() {
		log.Printf("  %s:%d", a, *port)
	}
	files := site()
	if *webDir != "" {
		files = os.DirFS(*webDir)
	}
	if *web < 0 {
		*web = *port
	}
	if files != nil && *web > 0 {
		if l, err := net.Listen("tcp", fmt.Sprintf(":%d", *web)); err != nil {
			log.Printf("no browser version, cannot use TCP port %d: %v", *web, err)
		} else {
			go serveWeb(l, browsers, files)
			log.Printf("browser version on TCP port %d:", *web)
			for _, a := range addresses() {
				log.Printf("  http://%s:%d", a, *web)
			}
		}
	}
	log.Print("type help for commands")
	start := time.Now()
	tick := time.NewTicker(4 * time.Millisecond)
	defer tick.Stop()
	for {
		select {
		case p := <-packets:
			g.hear(1+time.Since(start).Seconds(), p.from, p.data)
		case <-tick.C:
			g.step(1 + time.Since(start).Seconds())
		case line := <-lines:
			if g.command(line) {
				quit <- "asked to"
			}
		case <-interrupt:
			quit <- "interrupted"
		case why := <-quit:
			g.close()
			log.Printf("closed: %s", why)
			return
		}
	}
}

// game is what runs behind the port: one game or a hall of lobbies.
type game interface {
	hear(now float64, from netip.AddrPort, data []byte)
	step(float64)
	command(string) bool
	close()
}

type alone struct{ *server }

func (a alone) hear(now float64, from netip.AddrPort, data []byte) {
	a.now = max(a.now, now)
	if len(data) == 0 {
		a.lost(from)
		return
	}
	a.packet(from, data)
}

func (a alone) command(line string) bool { return command(a.server, line) }

func receive(conn *net.UDPConn, out chan<- packet) {
	buf := make([]byte, 2048)
	for {
		n, from, err := conn.ReadFromUDPAddrPort(buf)
		if errors.Is(err, net.ErrClosed) {
			return
		}
		if err != nil || n == 0 {
			continue // too long, or an echo of somebody who quit
		}
		select {
		case out <- packet{netip.AddrPortFrom(from.Addr().Unmap(), from.Port()), slices.Clone(buf[:n])}:
		default: // flooded: losing packets is better than falling behind
		}
	}
}

func addresses() []string {
	var o []string
	list, _ := net.InterfaceAddrs()
	for _, a := range list {
		if n, ok := a.(*net.IPNet); ok && n.IP.To4() != nil && !n.IP.IsLoopback() && !n.IP.IsLinkLocalUnicast() {
			o = append(o, n.IP.String())
		}
	}
	return o
}

// command runs a line typed in the server's window. True means quit.
func command(s *server, line string) bool {
	word, rest, _ := strings.Cut(strings.TrimSpace(line), " ")
	args := strings.Fields(rest)
	on := func(old bool) bool {
		if len(args) == 0 {
			return !old
		}
		return args[0] == "on"
	}
	switch word {
	case "":
	case "players", "status":
		fmt.Println(s.status())
	case "map":
		p, m := -1, s.cfg.mood
		if len(args) > 0 {
			p = slices.Index(placeIDs, args[0])
		}
		if len(args) > 1 {
			m = slices.Index(moodIDs, args[1])
		}
		if p < 0 || m < 0 {
			fmt.Println("usage: map", strings.Join(placeIDs, "|"), strings.Join(moodIDs, "|"))
			break
		}
		s.setMap(p, m)
	case "race":
		if !s.startRace() {
			fmt.Println("nobody is on the road")
		}
	case "stop":
		s.stopRace()
	case "say":
		s.say(rest)
	case "kick":
		if n, err := strconv.Atoi(rest); err != nil || !s.kick(n) {
			fmt.Println("no such player, see: players")
		}
	case "collisions":
		s.setRules(on(s.cfg.collide), s.cfg.traffic)
		fmt.Println("collisions:", s.cfg.collide)
	case "traffic":
		s.setRules(s.cfg.collide, on(s.cfg.traffic))
		fmt.Println("traffic:", s.cfg.traffic)
	case "quit", "exit":
		return true
	default:
		fmt.Println(help)
	}
	return false
}
