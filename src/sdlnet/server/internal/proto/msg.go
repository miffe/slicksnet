package proto

// Player is the 30 byte PLAYER record: name[21], level, flags, colors[6], car.
type Player [PlayerLen]byte

// Name returns the player's name.
func (p Player) Name() string { return CString(p[:21]) }

// MakePlayer builds a Player with the given name (rest zero).
func MakePlayer(name string) Player {
	var p Player
	copy(p[:21], name)
	return p
}

// Hello is the first reliable message of a peer.
type Hello struct {
	Protocol byte
	Players  []Player
	CRC000   uint32
	CRCDat   uint32
}

func (m Hello) Marshal() []byte {
	var x w
	x.u8(m.Protocol)
	x.u8(byte(len(m.Players)))
	for _, p := range m.Players {
		x.raw(p[:])
	}
	x.u32(m.CRC000)
	x.u32(m.CRCDat)
	return x.b
}

func ParseHello(b []byte) (Hello, error) {
	x := r{b: b}
	var m Hello
	m.Protocol = x.u8()
	n := int(x.u8())
	if n > 4 {
		return m, ErrShort
	}
	for i := 0; i < n; i++ {
		var p Player
		copy(p[:], x.take(PlayerLen))
		m.Players = append(m.Players, p)
	}
	m.CRC000 = x.u32()
	m.CRCDat = x.u32()
	return m, x.done()
}

// Welcome answers an accepted HELLO.
type Welcome struct {
	Session byte
	PeerID  byte
	Slots   []byte
}

func (m Welcome) Marshal() []byte {
	var x w
	x.u8(m.Session)
	x.u8(m.PeerID)
	x.u8(byte(len(m.Slots)))
	x.raw(m.Slots)
	return x.b
}

func ParseWelcome(b []byte) (Welcome, error) {
	x := r{b: b}
	var m Welcome
	m.Session = x.u8()
	m.PeerID = x.u8()
	n := int(x.u8())
	m.Slots = append([]byte(nil), x.take(n)...)
	return m, x.done()
}

// MarshalRefuse builds a REFUSE body.
func MarshalRefuse(reason string) []byte {
	var x w
	x.str(reason, 64)
	return x.b
}

// ParseRefuse returns the reason.
func ParseRefuse(b []byte) (string, error) {
	x := r{b: b}
	s := x.str(64)
	return s, x.done()
}

// SlotInfo is one entry of LOBBY.
type SlotInfo struct {
	Type   byte
	Peer   byte
	Player Player
	Ready  byte
}

// Lobby is the LOBBY message.
type Lobby struct {
	Owner byte
	State byte
	Slots [4]SlotInfo
}

func (m Lobby) Marshal() []byte {
	var x w
	x.u8(m.Owner)
	x.u8(m.State)
	for _, s := range m.Slots {
		x.u8(s.Type)
		x.u8(s.Peer)
		x.raw(s.Player[:])
		x.u8(s.Ready)
	}
	return x.b
}

func ParseLobby(b []byte) (Lobby, error) {
	x := r{b: b}
	var m Lobby
	m.Owner = x.u8()
	m.State = x.u8()
	for i := range m.Slots {
		s := &m.Slots[i]
		s.Type = x.u8()
		s.Peer = x.u8()
		copy(s.Player[:], x.take(PlayerLen))
		s.Ready = x.u8()
	}
	return m, x.done()
}

// PeerLeft is the PEER_LEFT message.
type PeerLeft struct{ Peer, SlotMask byte }

func (m PeerLeft) Marshal() []byte { return []byte{m.Peer, m.SlotMask} }

func ParsePeerLeft(b []byte) (PeerLeft, error) {
	x := r{b: b}
	m := PeerLeft{x.u8(), x.u8()}
	return m, x.done()
}

// Track is a playlist entry of MATCH.
type Track struct {
	Name string // up to 8 characters
	CRC  uint32
}

// SlotDef is one slot of MATCH.
type SlotDef struct {
	Type   byte
	Player Player
}

// Match is the MATCH message.
type Match struct {
	Seed     uint32
	TickHz   uint16 // ticks per second * 100
	Settings [SettingsLen]byte
	Tracks   []Track
	Slots    [4]SlotDef
}

func (m Match) Marshal() []byte {
	var x w
	x.u32(m.Seed)
	x.u16(m.TickHz)
	x.raw(m.Settings[:])
	x.u8(byte(len(m.Tracks)))
	for _, t := range m.Tracks {
		x.str(t.Name, 9)
		x.u32(t.CRC)
	}
	for _, s := range m.Slots {
		x.u8(s.Type)
		x.raw(s.Player[:])
	}
	return x.b
}

func ParseMatch(b []byte) (Match, error) {
	x := r{b: b}
	var m Match
	m.Seed = x.u32()
	m.TickHz = x.u16()
	copy(m.Settings[:], x.take(SettingsLen))
	n := int(x.u8())
	for i := 0; i < n; i++ {
		name := x.str(9)
		m.Tracks = append(m.Tracks, Track{name, x.u32()})
	}
	for i := range m.Slots {
		m.Slots[i].Type = x.u8()
		copy(m.Slots[i].Player[:], x.take(PlayerLen))
	}
	return m, x.done()
}

// ShopEntry is one human's result of the tuning shop.
type ShopEntry struct {
	Slot, Car byte
	Money     int16
	Upgrades  [13]int16
}

// ShopDone is the SHOP_DONE message.
type ShopDone struct{ Entries []ShopEntry }

func (m ShopDone) Marshal() []byte {
	var x w
	x.u8(byte(len(m.Entries)))
	for _, e := range m.Entries {
		x.u8(e.Slot)
		x.u8(e.Car)
		x.u16(uint16(e.Money))
		for _, u := range e.Upgrades {
			x.u16(uint16(u))
		}
	}
	return x.b
}

func ParseShopDone(b []byte) (ShopDone, error) {
	x := r{b: b}
	var m ShopDone
	n := int(x.u8())
	for i := 0; i < n && !x.err; i++ {
		var e ShopEntry
		e.Slot = x.u8()
		e.Car = x.u8()
		e.Money = x.i16()
		for j := range e.Upgrades {
			e.Upgrades[j] = x.i16()
		}
		m.Entries = append(m.Entries, e)
	}
	return m, x.done()
}

// RaceSetup is the RACE_SETUP message.
type RaceSetup struct {
	Race uint32
	Data []byte
}

func (m RaceSetup) Marshal() []byte {
	var x w
	x.u32(m.Race)
	x.u16(uint16(len(m.Data)))
	x.raw(m.Data)
	return x.b
}

func ParseRaceSetup(b []byte) (RaceSetup, error) {
	x := r{b: b}
	var m RaceSetup
	m.Race = x.u32()
	n := int(x.u16())
	m.Data = append([]byte(nil), x.take(n)...)
	return m, x.done()
}

// RaceNum is the body of READY and GO (a race number).
func MarshalRace(race uint32) []byte { var x w; x.u32(race); return x.b }

func ParseRace(b []byte) (uint32, error) {
	x := r{b: b}
	v := x.u32()
	return v, x.done()
}

// RaceDone is the RACE_DONE message.
type RaceDone struct{ Race, LastFrame uint32 }

func (m RaceDone) Marshal() []byte { var x w; x.u32(m.Race); x.u32(m.LastFrame); return x.b }

func ParseRaceDone(b []byte) (RaceDone, error) {
	x := r{b: b}
	m := RaceDone{x.u32(), x.u32()}
	return m, x.done()
}

// Desync is the DESYNC message (same layout as Hash without the hash).
type Desync struct{ Race, Frame uint32 }

func (m Desync) Marshal() []byte { var x w; x.u32(m.Race); x.u32(m.Frame); return x.b }

func ParseDesync(b []byte) (Desync, error) {
	x := r{b: b}
	m := Desync{x.u32(), x.u32()}
	return m, x.done()
}

// MarshalChat builds a CHAT body.
func MarshalChat(text string) []byte { var x w; x.str(text, 64); return x.b }

// ParseChat returns the text.
func ParseChat(b []byte) (string, error) {
	x := r{b: b}
	s := x.str(64)
	return s, x.done()
}

// InputEntry is one (slot, controls) pair of INPUT.
type InputEntry struct{ Slot, Ctl byte }

// Input is the INPUT datagram.
type Input struct {
	Seq     uint32
	Race    uint32 // race the Have acknowledgement refers to
	Have    uint32 // frames 0..Have-1 of Race received by the peer
	Done    uint32 // frames simulated by the peer (pacing)
	Entries []InputEntry
}

func (m Input) Marshal() []byte {
	var x w
	x.u32(m.Seq)
	x.u32(m.Race)
	x.u32(m.Have)
	x.u32(m.Done)
	x.u8(byte(len(m.Entries)))
	for _, e := range m.Entries {
		x.u8(e.Slot)
		x.u8(e.Ctl)
	}
	return x.b
}

func ParseInput(b []byte) (Input, error) {
	x := r{b: b}
	var m Input
	m.Seq = x.u32()
	m.Race = x.u32()
	m.Have = x.u32()
	m.Done = x.u32()
	n := int(x.u8())
	for i := 0; i < n && !x.err; i++ {
		m.Entries = append(m.Entries, InputEntry{x.u8(), x.u8()})
	}
	return m, x.done()
}

// Frame is one simulation frame.
type Frame struct {
	DT     byte
	Ctl    [4]byte
	Events byte
	AIMask byte
}

// Frames is the FRAMES datagram.
type Frames struct {
	Race, First uint32
	Frames      []Frame
}

func (m Frames) Marshal() []byte {
	var x w
	x.u32(m.Race)
	x.u32(m.First)
	x.u8(byte(len(m.Frames)))
	for _, f := range m.Frames {
		x.u8(f.DT)
		x.raw(f.Ctl[:])
		x.u8(f.Events)
		x.u8(f.AIMask)
	}
	return x.b
}

func ParseFrames(b []byte) (Frames, error) {
	x := r{b: b}
	var m Frames
	m.Race = x.u32()
	m.First = x.u32()
	n := int(x.u8())
	for i := 0; i < n && !x.err; i++ {
		var f Frame
		f.DT = x.u8()
		copy(f.Ctl[:], x.take(4))
		f.Events = x.u8()
		f.AIMask = x.u8()
		m.Frames = append(m.Frames, f)
	}
	return m, x.done()
}

// Hash is the HASH datagram.
type Hash struct{ Race, Frame, Hash uint32 }

func (m Hash) Marshal() []byte { var x w; x.u32(m.Race); x.u32(m.Frame); x.u32(m.Hash); return x.b }

func ParseHash(b []byte) (Hash, error) {
	x := r{b: b}
	m := Hash{x.u32(), x.u32(), x.u32()}
	return m, x.done()
}

// MarshalU32 / ParseU32 handle the bodies consisting of one u32 (PING, PONG, DISCOVER, LIST, CONNECT).
func MarshalU32(v uint32) []byte { var x w; x.u32(v); return x.b }

func ParseU32(b []byte) (uint32, error) {
	x := r{b: b}
	v := x.u32()
	return v, x.done()
}

// MarshalAck builds an ACK body.
func MarshalAck(next uint16) []byte { var x w; x.u16(next); return x.b }

// ParseAck returns next_expected.
func ParseAck(b []byte) (uint16, error) {
	x := r{b: b}
	v := x.u16()
	return v, x.done()
}

// Announce is the LAN discovery answer.
type Announce struct {
	Nonce  uint32
	Name   string
	Humans byte
	Max    byte
	State  byte
	Port   uint16
}

func (m Announce) Marshal() []byte {
	var x w
	x.u32(m.Nonce)
	x.str(m.Name, NameLen)
	x.u8(m.Humans)
	x.u8(m.Max)
	x.u8(m.State)
	x.u16(m.Port)
	return x.b
}

func ParseAnnounce(b []byte) (Announce, error) {
	x := r{b: b}
	var m Announce
	m.Nonce = x.u32()
	m.Name = x.str(NameLen)
	m.Humans, m.Max, m.State = x.u8(), x.u8(), x.u8()
	m.Port = x.u16()
	return m, x.done()
}

// GameInfo describes a listed game.
type GameInfo struct {
	ID     uint32
	Name   string
	Humans byte
	Max    byte
	State  byte
	Kind   byte // 0 server-hosted, 1 in-game host
	IP     [4]byte
	Port   uint16
}

func (g GameInfo) put(x *w) {
	x.u32(g.ID)
	x.str(g.Name, NameLen)
	x.u8(g.Humans)
	x.u8(g.Max)
	x.u8(g.State)
	x.u8(g.Kind)
	x.raw(g.IP[:])
	x.u16(g.Port)
}

func (g *GameInfo) get(x *r) {
	g.ID = x.u32()
	g.Name = x.str(NameLen)
	g.Humans, g.Max, g.State, g.Kind = x.u8(), x.u8(), x.u8(), x.u8()
	copy(g.IP[:], x.take(4))
	g.Port = x.u16()
}

// Listed is one LISTED datagram.
type Listed struct {
	Nonce uint32
	Games []GameInfo
}

func (m Listed) Marshal() []byte {
	var x w
	x.u32(m.Nonce)
	x.u8(byte(len(m.Games)))
	for _, g := range m.Games {
		g.put(&x)
	}
	return x.b
}

func ParseListed(b []byte) (Listed, error) {
	x := r{b: b}
	var m Listed
	m.Nonce = x.u32()
	n := int(x.u8())
	for i := 0; i < n && !x.err; i++ {
		var g GameInfo
		g.get(&x)
		m.Games = append(m.Games, g)
	}
	return m, x.done()
}

// MaxGamesPerListed is how many GAMEINFOs fit in one LISTED datagram.
const MaxGamesPerListed = (MaxPkt - HdrLen - 5) / GameInfoLen

// Register is the REGISTER datagram of an in-game host.
type Register struct {
	Name   string
	Humans byte
	State  byte
}

func (m Register) Marshal() []byte {
	var x w
	x.str(m.Name, NameLen)
	x.u8(m.Humans)
	x.u8(m.State)
	return x.b
}

func ParseRegister(b []byte) (Register, error) {
	x := r{b: b}
	m := Register{Name: x.str(NameLen)}
	m.Humans, m.State = x.u8(), x.u8()
	return m, x.done()
}

// MarshalCreate builds a CREATE body.
func MarshalCreate(name string) []byte { var x w; x.str(name, NameLen); return x.b }

// ParseCreate returns the game name.
func ParseCreate(b []byte) (string, error) {
	x := r{b: b}
	s := x.str(NameLen)
	return s, x.done()
}

// Introduce is the INTRODUCE datagram: the other side's public IPv4 address (bytes in network order)
// and port.
type Introduce struct {
	IP   [4]byte
	Port uint16
}

func (m Introduce) Marshal() []byte { var x w; x.raw(m.IP[:]); x.u16(m.Port); return x.b }

func ParseIntroduce(b []byte) (Introduce, error) {
	x := r{b: b}
	var m Introduce
	copy(m.IP[:], x.take(4))
	m.Port = x.u16()
	return m, x.done()
}

// Relay is the RELAY datagram: an id and an embedded complete protocol datagram.
type Relay struct {
	ID     uint32
	Packet []byte
}

func (m Relay) Marshal() []byte { var x w; x.u32(m.ID); x.raw(m.Packet); return x.b }

func ParseRelay(b []byte) (Relay, error) {
	x := r{b: b}
	m := Relay{ID: x.u32()}
	if x.err {
		return m, ErrShort
	}
	m.Packet = x.b
	return m, nil
}
