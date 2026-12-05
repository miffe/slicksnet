package server

import (
	"strings"
	"testing"
	"time"

	"slicksnet/internal/authority"
	"slicksnet/internal/proto"
)

func matchMsg() proto.Match {
	m := proto.Match{Seed: 1234, TickHz: 9102, Tracks: []proto.Track{{Name: "DEMO", CRC: trackCRC}}}
	m.Slots[0] = proto.SlotDef{Type: proto.SlotHuman, Player: proto.MakePlayer("ann")}
	return m
}

// twoPeers builds a session with A (1 human, owner) and B (2 humans).
func twoPeers(t *testing.T, s *Server) (a, b *tclient) {
	a, b = udpClient(t, s), udpClient(t, s)
	id := a.create("test")
	wa := a.hello(id, "ann")
	if wa.PeerID != 0 || len(wa.Slots) != 1 || wa.Slots[0] != 0 || wa.Session != id {
		t.Fatalf("welcome A %+v", wa)
	}
	wb := b.hello(id, "bob", "bea")
	if wb.PeerID != 1 || len(wb.Slots) != 2 || wb.Slots[0] != 1 || wb.Slots[1] != 2 {
		t.Fatalf("welcome B %+v", wb)
	}
	return
}

func lastLobby(t *testing.T, c *tclient, wantPeers int) proto.Lobby {
	t.Helper()
	for {
		l, err := proto.ParseLobby(c.expect(proto.MLobby))
		if err != nil {
			t.Fatal(err)
		}
		n := 0
		for _, s := range l.Slots {
			if s.Type == proto.SlotHuman {
				n++
			}
		}
		if n == wantPeers {
			return l
		}
	}
}

func startRace(t *testing.T, a, b *tclient) {
	t.Helper()
	a.sendRel(proto.MMatch, matchMsg().Marshal())
	m, err := proto.ParseMatch(b.expect(proto.MMatch))
	if err != nil || m.Seed != 1234 || m.TickHz != 9102 {
		t.Fatalf("match relay %v %+v", err, m)
	}
	b.sendRel(proto.MShopDone, proto.ShopDone{Entries: []proto.ShopEntry{{Slot: 1, Car: 2, Money: 500}, {Slot: 2, Car: 3, Money: 400}}}.Marshal())
	sd, _ := proto.ParseShopDone(a.expect(proto.MShopDone))
	if len(sd.Entries) != 2 || sd.Entries[1].Money != 400 {
		t.Fatalf("shop relay %+v", sd)
	}
	a.sendRel(proto.MRaceSet, proto.RaceSetup{Race: 0, Data: []byte("setup-block")}.Marshal())
	rs, _ := proto.ParseRaceSetup(b.expect(proto.MRaceSet))
	if string(rs.Data) != "setup-block" {
		t.Fatalf("race setup relay %+v", rs)
	}
	a.sendRel(proto.MReady, proto.MarshalRace(0))
	select { // GO must wait for B
	case m := <-a.msgs:
		if m.mt == proto.MGo {
			t.Fatal("GO before every peer is READY")
		}
	case <-time.After(150 * time.Millisecond):
	}
	b.sendRel(proto.MReady, proto.MarshalRace(0))
	a.expect(proto.MGo)
	b.expect(proto.MGo)
}

func TestLobbyAndRefusal(t *testing.T) {
	s := startServer(t, 5*time.Second)
	a, b := twoPeers(t, s)
	l := lastLobby(t, a, 3)
	if l.Owner != 0 || l.State != 0 || l.Slots[0].Player.Name() != "ann" || l.Slots[1].Peer != 1 || l.Slots[2].Player.Name() != "bea" || l.Slots[3].Type != proto.SlotEmpty {
		t.Fatalf("lobby %+v", l)
	}
	lastLobby(t, b, 3)

	// bad data CRC, full game, unknown session
	c := udpClient(t, s)
	c.session = 1
	bad := proto.Hello{Protocol: proto.GameVersion, Players: []proto.Player{proto.MakePlayer("x")}, CRC000: 1, CRCDat: testCRCDat}
	c.sendRel(proto.MHello, bad.Marshal())
	if r, _ := proto.ParseRefuse(c.expect(proto.MRefuse)); r == "" {
		t.Fatal("no reason")
	}
	d := udpClient(t, s)
	d.session = 1
	d.sendRel(proto.MHello, proto.Hello{Protocol: proto.GameVersion, Players: []proto.Player{proto.MakePlayer("y"), proto.MakePlayer("z")}, CRC000: testCRC000, CRCDat: testCRCDat}.Marshal())
	d.expect(proto.MRefuse) // only one slot left
	e := udpClient(t, s)
	e.session = 77
	e.sendRel(proto.MHello, proto.Hello{Protocol: proto.GameVersion, Players: []proto.Player{proto.MakePlayer("y")}, CRC000: testCRC000, CRCDat: testCRCDat}.Marshal())
	e.expect(proto.MRefuse)
	f := udpClient(t, s)
	f.session = 1
	f.sendRel(proto.MHello, proto.Hello{Protocol: 9, Players: []proto.Player{proto.MakePlayer("y")}}.Marshal())
	f.expect(proto.MRefuse)
	// a game from before GameVersion 2 (HELLO protocol 1) is told to update
	g := udpClient(t, s)
	g.session = 1
	g.sendRel(proto.MHello, proto.Hello{Protocol: 1, Players: []proto.Player{proto.MakePlayer("o")}, CRC000: testCRC000, CRCDat: testCRCDat}.Marshal())
	if r, _ := proto.ParseRefuse(g.expect(proto.MRefuse)); !strings.Contains(r, "update") {
		t.Errorf("old game refused with %q", r)
	}

	// non-owner MATCH is ignored; owner leaving ends the session for everybody
	b.sendRel(proto.MMatch, matchMsg().Marshal())
	a.sendRel(proto.MLeave, nil)
	r, _ := proto.ParseRefuse(b.expect(proto.MRefuse))
	if r == "" {
		t.Fatal("expected session end notice")
	}
}

func TestRaceFramesInputsEvents(t *testing.T) {
	s := startServer(t, 5*time.Second)
	a, b := twoPeers(t, s)
	startRace(t, a, b)

	// B drives slot 1 (accel+right = 1|8), A slot 0 (brake=2); an input for a foreign slot is ignored.
	stopIn := make(chan struct{})
	go func() {
		for seq := uint32(1); ; seq++ {
			select {
			case <-stopIn:
				return
			case <-time.After(15 * time.Millisecond):
			}
			b.send(proto.Build(proto.TInput, b.session, proto.Input{Seq: seq, Done: 1 << 30, Entries: []proto.InputEntry{{Slot: 1, Ctl: 9}, {Slot: 0, Ctl: 31}}}.Marshal()))
			a.send(proto.Build(proto.TInput, a.session, proto.Input{Seq: seq, Done: 1 << 30, Entries: []proto.InputEntry{{Slot: 0, Ctl: 2}}}.Marshal()))
		}
	}()
	defer close(stopIn)

	time.Sleep(300 * time.Millisecond)
	a.sendRel(proto.MEvent, []byte{proto.EvEndRace})
	b.sendRel(proto.MEvent, []byte{proto.EvEndMatch}) // not the owner: ignored

	got := map[uint32]proto.Frame{}
	var maxFrame uint32
	deadline := time.After(1500 * time.Millisecond)
collect:
	for {
		select {
		case f := <-b.frames:
			if f.Race != 0 || len(f.Frames) < 1 || len(f.Frames) > 150 {
				t.Fatalf("bad frames packet %+v", f)
			}
			for i, fr := range f.Frames {
				n := f.First + uint32(i)
				if old, ok := got[n]; ok && old != fr {
					t.Fatalf("frame %d changed between packets", n)
				}
				got[n] = fr
				maxFrame = max(maxFrame, n)
			}
		case <-deadline:
			break collect
		}
	}
	// clock: ~70 frames per second (1.5 s window plus setup time)
	if maxFrame < 85 || maxFrame > 140 { // (setup time varies)
		t.Fatalf("last frame %d, expected about 105", maxFrame)
	}
	// dt = timer ticks elapsed in real time (91.02 ticks/s): 1..3 per frame at ~70 fps
	var sawEnd, sawIn, sawEndMatch bool
	ticks := 0
	for n := uint32(0); n <= maxFrame; n++ {
		fr, ok := got[n]
		if !ok {
			t.Fatalf("frame %d missing on loopback", n)
		}
		if fr.DT < 1 || fr.DT > 3 {
			t.Fatalf("frame %d dt %d", n, fr.DT)
		}
		ticks += int(fr.DT)
		if fr.Ctl[1] == 9 && fr.Ctl[0] == 2 {
			sawIn = true
		}
		if fr.Ctl[2] != 0 || fr.Ctl[3] != 0 {
			t.Fatalf("frame %d: inputs for slots nobody drives: %v", n, fr.Ctl)
		}
		if fr.Events&proto.EvEndRace != 0 {
			sawEnd = true
		}
		if fr.Events&proto.EvEndMatch != 0 {
			sawEndMatch = true
		}
	}
	if per := float64(ticks) * 70 / float64(maxFrame+1); per < 80 || per > 100 {
		t.Fatalf("%.1f ticks per 70 frames, want ~91", per)
	}
	if !sawIn || !sawEnd || sawEndMatch {
		t.Fatalf("inputs seen %v, END_RACE %v, END_MATCH(from non-owner) %v", sawIn, sawEnd, sawEndMatch)
	}

	// RACE_DONE stops the clock
	a.sendRel(proto.MRaceDone, proto.RaceDone{Race: 0, LastFrame: maxFrame}.Marshal())
	time.Sleep(200 * time.Millisecond)
	for len(a.frames) > 0 {
		<-a.frames
	}
	time.Sleep(250 * time.Millisecond)
	if len(a.frames) != 0 {
		t.Fatalf("frames still flowing after RACE_DONE (%d)", len(a.frames))
	}
	// NEXT is relayed from the owner
	a.sendRel(proto.MNext, []byte{1})
	if nx := b.expect(proto.MNext); nx[0] != 1 {
		t.Fatal("next")
	}
	if l := lastLobby(t, b, 3); l.State != 0 {
		t.Fatalf("session should be back in lobby state: %+v", l)
	}
}

func TestDesync(t *testing.T) {
	s := startServer(t, 5*time.Second)
	a, b := twoPeers(t, s)
	startRace(t, a, b)
	a.send(proto.Build(proto.THash, a.session, proto.Hash{Race: 0, Frame: 0, Hash: 1}.Marshal()))
	b.send(proto.Build(proto.THash, b.session, proto.Hash{Race: 0, Frame: 0, Hash: 1}.Marshal()))
	a.send(proto.Build(proto.THash, a.session, proto.Hash{Race: 0, Frame: 35, Hash: 111}.Marshal()))
	b.send(proto.Build(proto.THash, b.session, proto.Hash{Race: 0, Frame: 35, Hash: 222}.Marshal()))
	for _, c := range []*tclient{a, b} {
		d, err := proto.ParseDesync(c.expect(proto.MDesync))
		if err != nil || d.Race != 0 || d.Frame != 35 {
			t.Fatalf("desync %v %+v", err, d)
		}
	}
	time.Sleep(100 * time.Millisecond)
	for len(a.frames) > 0 {
		<-a.frames
	}
	time.Sleep(200 * time.Millisecond)
	if len(a.frames) != 0 {
		t.Fatal("clock must stop after DESYNC")
	}
}

func TestTimeoutBecomesAI(t *testing.T) {
	s := startServer(t, 400*time.Millisecond)
	a, b := twoPeers(t, s)
	startRace(t, a, b)
	b.close() // stops its pings and acks: B goes silent
	deadline := time.After(3 * time.Second)
	for {
		select {
		case f := <-a.frames:
			for _, fr := range f.Frames {
				if fr.AIMask != 0 {
					if fr.AIMask != 0b110 {
						t.Fatalf("ai_mask %03b, want 110 (B's slots)", fr.AIMask)
					}
					return
				}
			}
		case <-deadline:
			t.Fatal("no ai_mask frame")
		}
	}
}

func TestPeerLeftInLobby(t *testing.T) {
	s := startServer(t, 5*time.Second)
	a, b := twoPeers(t, s)
	b.sendRel(proto.MLeave, nil)
	pl, err := proto.ParsePeerLeft(a.expect(proto.MPeerLeft))
	if err != nil || pl.Peer != 1 || pl.SlotMask != 0b110 {
		t.Fatalf("%v %+v", err, pl)
	}
	lastLobby(t, a, 1)
}

func TestMatchValidation(t *testing.T) {
	s := startServer(t, 5*time.Second)
	a, b := twoPeers(t, s)
	m := matchMsg()
	m.Tracks[0].CRC ^= 1
	a.sendRel(proto.MMatch, m.Marshal())
	a.expect(proto.MChat)
	select {
	case <-b.msgs:
	case <-time.After(100 * time.Millisecond):
	}
	_ = b
}

func TestDTForTicks(t *testing.T) {
	// 91.02 ticks/s: after 1 s 91 ticks are due, minus what was handed out
	if dt := authority.DTForTicks(time.Second, 9102, 0); dt != 91 {
		t.Fatalf("dt after 1 s: %d", dt)
	}
	if dt := authority.DTForTicks(time.Second, 9102, 90); dt != 1 {
		t.Fatalf("dt with 90 issued: %d", dt)
	}
}
