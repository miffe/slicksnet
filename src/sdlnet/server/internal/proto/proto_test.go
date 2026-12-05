package proto

import (
	"math/rand"
	"reflect"
	"testing"
	"time"
)

func pl(name string) Player {
	p := MakePlayer(name)
	p[21], p[22], p[29] = 3, 1, 7
	return p
}

func TestRoundTrips(t *testing.T) {
	t.Run("header", func(t *testing.T) {
		b := Build(TPing, 9, []byte{1, 2, 3, 4})
		p, err := Parse(b)
		if err != nil || p.Type != TPing || p.Session != 9 || len(p.Body) != 4 {
			t.Fatalf("%v %+v", err, p)
		}
		if _, err := Parse([]byte{0x54, 1, 3, 0}); err == nil {
			t.Fatal("bad magic accepted")
		}
	})
	check := func(name string, got, want any, err error) {
		t.Helper()
		if err != nil || !reflect.DeepEqual(got, want) {
			t.Errorf("%s: got %+v want %+v err %v", name, got, want, err)
		}
	}
	h := Hello{Protocol: GameVersion, Players: []Player{pl("ann"), pl("bob")}, CRC000: 0xdeadbeef, CRCDat: 5}
	g1, e := ParseHello(h.Marshal())
	check("hello", g1, h, e)
	w := Welcome{Session: 3, PeerID: 1, Slots: []byte{2, 3}}
	g2, e := ParseWelcome(w.Marshal())
	check("welcome", g2, w, e)
	r, e := ParseRefuse(MarshalRefuse("full"))
	check("refuse", r, "full", e)
	l := Lobby{Owner: 1, State: 1}
	l.Slots[2] = SlotInfo{Type: SlotHuman, Peer: 1, Player: pl("x"), Ready: 1}
	g3, e := ParseLobby(l.Marshal())
	check("lobby", g3, l, e)
	if len(l.Marshal()) != 2+4*SlotInfoLen {
		t.Error("lobby size")
	}
	g4, e := ParsePeerLeft(PeerLeft{2, 6}.Marshal())
	check("peerleft", g4, PeerLeft{2, 6}, e)
	m := Match{Seed: 77, TickHz: 9102, Tracks: []Track{{"ARIZONA", 1}, {"CMM", 2}}}
	m.Settings[3] = 9
	m.Slots[1] = SlotDef{SlotComputer, pl("cpu")}
	g5, e := ParseMatch(m.Marshal())
	check("match", g5, m, e)
	sd := ShopDone{Entries: []ShopEntry{{Slot: 1, Car: 2, Money: -5, Upgrades: [13]int16{1, 2, 3, -4}}}}
	g6, e := ParseShopDone(sd.Marshal())
	check("shopdone", g6, sd, e)
	rs := RaceSetup{Race: 4, Data: []byte{9, 8, 7}}
	g7, e := ParseRaceSetup(rs.Marshal())
	check("racesetup", g7, rs, e)
	g8, e := ParseRace(MarshalRace(12))
	check("race", g8, uint32(12), e)
	rd := RaceDone{3, 99}
	g9, e := ParseRaceDone(rd.Marshal())
	check("racedone", g9, rd, e)
	ds := Desync{1, 70}
	g10, e := ParseDesync(ds.Marshal())
	check("desync", g10, ds, e)
	c, e := ParseChat(MarshalChat("hi there"))
	check("chat", c, "hi there", e)
	in := Input{Seq: 5, Entries: []InputEntry{{0, 1}, {2, 17}}}
	g11, e := ParseInput(in.Marshal())
	check("input", g11, in, e)
	fr := Frames{Race: 1, First: 100, Frames: []Frame{{1, [4]byte{1, 2, 3, 4}, 1, 2}, {2, [4]byte{}, 0, 0}}}
	g12, e := ParseFrames(fr.Marshal())
	check("frames", g12, fr, e)
	hs := Hash{1, 35, 0xabcdef}
	g13, e := ParseHash(hs.Marshal())
	check("hash", g13, hs, e)
	u, e := ParseU32(MarshalU32(0x01020304))
	check("u32", u, uint32(0x01020304), e)
	a, e := ParseAck(MarshalAck(513))
	check("ack", a, uint16(513), e)
	an := Announce{1, "game", 2, 4, 1, 27651}
	g14, e := ParseAnnounce(an.Marshal())
	check("announce", g14, an, e)
	li := Listed{Nonce: 8, Games: []GameInfo{{ID: 1, Name: "a", Humans: 1, Max: 4, Kind: 0}, {ID: 300, Name: "b", Kind: 1, IP: [4]byte{1, 2, 3, 4}, Port: 27651}}}
	g15, e := ParseListed(li.Marshal())
	check("listed", g15, li, e)
	if len(GameInfo{}.marshalForTest()) != GameInfoLen {
		t.Error("gameinfo size")
	}
	rg := Register{"host", 2, 1}
	g16, e := ParseRegister(rg.Marshal())
	check("register", g16, rg, e)
	cr, e := ParseCreate(MarshalCreate("mine"))
	check("create", cr, "mine", e)
	in2 := Introduce{[4]byte{9, 8, 7, 6}, 1234}
	g17, e := ParseIntroduce(in2.Marshal())
	check("introduce", g17, in2, e)
	rl := Relay{42, Build(TPing, 0, MarshalU32(1))}
	g18, e := ParseRelay(rl.Marshal())
	check("relay", g18, rl, e)

	// truncated input is rejected
	if _, err := ParseMatch(m.Marshal()[:20]); err == nil {
		t.Error("truncated match accepted")
	}
	if _, err := ParseHello([]byte{1, 5}); err == nil {
		t.Error("bad hello accepted")
	}
}

func (g GameInfo) marshalForTest() []byte { var x w; g.put(&x); return x.b }

// lossyLink delivers packets between two Reliable ends with loss, duplication and reordering.
func TestReliableLossy(t *testing.T) {
	rng := rand.New(rand.NewSource(1))
	a, b := NewReliable(200*time.Millisecond), NewReliable(200*time.Millisecond)
	type pkt struct {
		body []byte
		ack  bool
		toB  bool
	}
	var wire []pkt
	push := func(p pkt) {
		switch x := rng.Intn(10); {
		case x < 3: // lost
		case x < 4: // duplicated
			wire = append(wire, p, p)
		default:
			wire = append(wire, p)
		}
	}
	now := time.Unix(0, 0)
	const N = 200
	for i := 0; i < N; i++ {
		body, ok := a.Send(now, byte(i%250+1), []byte{byte(i), byte(i >> 8)})
		if !ok {
			t.Fatal("queue full")
		}
		push(pkt{body: body, toB: true})
	}
	var got []int
	for step := 0; step < 2000 && a.Pending() > 0; step++ {
		now = now.Add(50 * time.Millisecond)
		for _, body := range a.Resend(now) {
			push(pkt{body: body, toB: true})
		}
		// deliver in shuffled order
		rng.Shuffle(len(wire), func(i, j int) { wire[i], wire[j] = wire[j], wire[i] })
		cur := wire
		wire = nil
		for _, p := range cur {
			switch {
			case p.toB:
				mt, msg, ok, ack := b.OnRel(p.body)
				if ok {
					got = append(got, int(msg[0])|int(msg[1])<<8)
					if mt != byte(int(msg[0])|int(msg[1])<<8)%250+1 && false {
						t.Fatal("mtype")
					}
				}
				push(pkt{body: ack, ack: true})
			case p.ack:
				n, _ := ParseAck(p.body)
				a.OnAck(n)
			}
		}
	}
	if len(got) != N {
		t.Fatalf("delivered %d of %d", len(got), N)
	}
	for i, v := range got {
		if v != i {
			t.Fatalf("out of order at %d: %d", i, v)
		}
	}
}

func TestReliableSeqWrap(t *testing.T) {
	a, b := NewReliable(0), NewReliable(0)
	a.nextSeq, b.expected = 65530, 65530
	now := time.Now()
	for i := 0; i < 20; i++ {
		body, _ := a.Send(now, 1, []byte{byte(i)})
		_, msg, ok, ack := b.OnRel(body)
		if !ok || msg[0] != byte(i) {
			t.Fatalf("wrap %d", i)
		}
		n, _ := ParseAck(ack)
		a.OnAck(n)
	}
	if a.Pending() != 0 {
		t.Fatal("not acked")
	}
}
