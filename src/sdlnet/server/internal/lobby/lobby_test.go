package lobby

import (
	"net/netip"
	"sync"
	"testing"
	"time"

	"slicksnet/internal/authority"
	"slicksnet/internal/proto"
)

type fakeEP struct {
	addr netip.AddrPort
	mu   sync.Mutex
	got  []proto.Packet
}

func ep(s string) *fakeEP                  { return &fakeEP{addr: netip.MustParseAddrPort(s)} }
func (e *fakeEP) Key() string              { return "udp:" + e.addr.String() }
func (e *fakeEP) AddrPort() netip.AddrPort { return e.addr }
func (e *fakeEP) Send(p []byte, _ bool) {
	pk, err := proto.Parse(p)
	if err != nil {
		panic(err)
	}
	pk.Body = append([]byte(nil), pk.Body...)
	e.mu.Lock()
	e.got = append(e.got, pk)
	e.mu.Unlock()
}
func (e *fakeEP) take(t byte) []proto.Packet {
	e.mu.Lock()
	defer e.mu.Unlock()
	var out, rest []proto.Packet
	for _, p := range e.got {
		if p.Type == t {
			out = append(out, p)
		} else {
			rest = append(rest, p)
		}
	}
	e.got = rest
	return out
}

type clock struct{ t time.Time }

func (c *clock) now() time.Time { return c.t }

func setup() (*Lobby, *clock) {
	c := &clock{time.Unix(1000, 0)}
	return New(authority.New(authority.Config{Now: c.now}), nil, c.now), c
}

func send(l *Lobby, e *fakeEP, typ byte, body []byte) {
	l.Handle(e, proto.Packet{Type: typ, Body: body})
}

func list(t *testing.T, l *Lobby, e *fakeEP) []proto.GameInfo {
	t.Helper()
	send(l, e, proto.TList, proto.MarshalU32(77))
	var games []proto.GameInfo
	for _, p := range e.take(proto.TListed) {
		m, err := proto.ParseListed(p.Body)
		if err != nil || m.Nonce != 77 {
			t.Fatalf("bad LISTED %v %v", err, m.Nonce)
		}
		games = append(games, m.Games...)
	}
	return games
}

func TestRegisterListExpire(t *testing.T) {
	l, c := setup()
	host, cl := ep("1.2.3.4:27651"), ep("5.6.7.8:1000")
	if g := list(t, l, cl); len(g) != 0 {
		t.Fatalf("expected empty list, got %v", g)
	}
	send(l, host, proto.TRegister, proto.Register{Name: "Joe's game", Humans: 2, State: 0}.Marshal())
	g := list(t, l, cl)
	if len(g) != 1 || g[0].Name != "Joe's game" || g[0].Humans != 2 || g[0].Kind != 1 || g[0].Port != 27651 || g[0].IP != [4]byte{1, 2, 3, 4} || g[0].ID < 256 {
		t.Fatalf("bad list %+v", g)
	}
	c.t = c.t.Add(10 * time.Second)
	send(l, host, proto.TRegister, proto.Register{Name: "Joe's game", Humans: 3}.Marshal())
	c.t = c.t.Add(10 * time.Second) // 20 s since first, 10 s since refresh
	if g := list(t, l, cl); len(g) != 1 || g[0].Humans != 3 {
		t.Fatalf("host should still be listed: %+v", g)
	}
	c.t = c.t.Add(16 * time.Second)
	if g := list(t, l, cl); len(g) != 0 {
		t.Fatalf("host should have expired: %+v", g)
	}
}

func TestServerHostedListedAndCreate(t *testing.T) {
	l, _ := setup()
	cl := ep("5.6.7.8:1000")
	send(l, cl, proto.TCreate, proto.MarshalCreate("srv game"))
	cr := cl.take(proto.TCreated)
	if len(cr) != 1 || cr[0].Body[0] == 0 {
		t.Fatalf("no CREATED: %v", cr)
	}
	id := cr[0].Body[0]
	g := list(t, l, cl)
	if len(g) != 1 || g[0].Kind != 0 || g[0].ID != uint32(id) || g[0].Name != "srv game" {
		t.Fatalf("%+v", g)
	}
	// CONNECT to a server-hosted game answers with the session id
	send(l, ep("9.9.9.9:9"), proto.TConnect, proto.MarshalU32(uint32(id)))
	o := ep("9.9.9.9:9")
	send(l, o, proto.TConnect, proto.MarshalU32(uint32(id)))
	if p := o.take(proto.TCreated); len(p) != 1 || p[0].Body[0] != id {
		t.Fatalf("connect: %v", p)
	}
}

func TestConnectIntroduce(t *testing.T) {
	l, _ := setup()
	host, cl := ep("1.2.3.4:27651"), ep("5.6.7.8:4000")
	send(l, host, proto.TRegister, proto.Register{Name: "g"}.Marshal())
	id := list(t, l, cl)[0].ID
	send(l, cl, proto.TConnect, proto.MarshalU32(id))
	ci, hi := cl.take(proto.TIntroduce), host.take(proto.TIntroduce)
	if len(ci) != 1 || len(hi) != 1 {
		t.Fatalf("introduce counts %d %d", len(ci), len(hi))
	}
	a, _ := proto.ParseIntroduce(ci[0].Body)
	b, _ := proto.ParseIntroduce(hi[0].Body)
	if a.IP != [4]byte{1, 2, 3, 4} || a.Port != 27651 || b.IP != [4]byte{5, 6, 7, 8} || b.Port != 4000 {
		t.Fatalf("wrong addresses %+v %+v", a, b)
	}
}

func TestRelay(t *testing.T) {
	l, _ := setup()
	host, c1, c2 := ep("1.2.3.4:27651"), ep("5.6.7.8:4000"), ep("5.6.7.9:4001")
	send(l, host, proto.TRegister, proto.Register{Name: "g"}.Marshal())
	id := list(t, l, c1)[0].ID
	ping := proto.Build(proto.TPing, 0, proto.MarshalU32(5))
	send(l, c1, proto.TRelay, proto.Relay{ID: id, Packet: ping}.Marshal())
	send(l, c2, proto.TRelay, proto.Relay{ID: id, Packet: ping}.Marshal())
	rs := host.take(proto.TRelay)
	if len(rs) != 2 {
		t.Fatalf("host got %d relays", len(rs))
	}
	r1, _ := proto.ParseRelay(rs[0].Body)
	r2, _ := proto.ParseRelay(rs[1].Body)
	if r1.ID == r2.ID || string(r1.Packet) != string(ping) {
		t.Fatalf("tokens not distinct / payload changed: %+v %+v", r1, r2)
	}
	// the same client keeps its token
	send(l, c1, proto.TRelay, proto.Relay{ID: id, Packet: ping}.Marshal())
	r3, _ := proto.ParseRelay(host.take(proto.TRelay)[0].Body)
	if r3.ID != r1.ID {
		t.Fatal("token changed")
	}
	// host answers client 2 only
	pong := proto.Build(proto.TPong, 0, proto.MarshalU32(5))
	send(l, host, proto.TRelay, proto.Relay{ID: r2.ID, Packet: pong}.Marshal())
	if len(c1.take(proto.TRelay)) != 0 {
		t.Fatal("client 1 must not receive")
	}
	back := c2.take(proto.TRelay)
	if len(back) != 1 {
		t.Fatal("client 2 got nothing")
	}
	rb, _ := proto.ParseRelay(back[0].Body)
	if rb.ID != id || string(rb.Packet) != string(pong) {
		t.Fatalf("bad relay back %+v", rb)
	}
	// garbage / unknown ids are dropped
	send(l, c1, proto.TRelay, proto.Relay{ID: 99999, Packet: ping}.Marshal())
	send(l, host, proto.TRelay, proto.Relay{ID: 4242, Packet: pong}.Marshal())
}
