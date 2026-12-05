// Package authority implements the frame authority for server-hosted sessions: peers, slots, the
// 70 Hz frame clock, input merging, relays of owner messages and desync detection. The server never
// simulates the game.
package authority

import (
	"fmt"
	"log/slog"
	"sort"
	"strings"
	"sync"
	"time"

	"slicksnet/internal/proto"
)

// Data is what the server knows about the game data, to validate HELLO and MATCH. A zero Data
// disables validation.
type Data struct {
	CRC000, CRCDat uint32
	Valid          bool              // CRC000/CRCDat are known
	Tracks         map[string]uint32 // upper case track name (no extension) -> CRC32 of the .SS file
}

// Config configures a Manager.
type Config struct {
	Data      Data
	Logger    *slog.Logger
	Now       func() time.Time
	Timeout   time.Duration // silence after which a peer is dropped (default 5 s)
	Resend    time.Duration // reliable resend interval (default 200 ms)
	FrameRate int           // frames per second (default 70)
}

const (
	stateLobby = 0
	stateMatch = 1

	phaseIdle    = 0
	phaseLoading = 1 // RACE_SETUP sent, waiting for READY of every peer
	phaseRacing  = 2 // frame clock running

	maxSessions = 255
	emptyTTL    = 30 * time.Second
	closeGrace  = time.Second
	histLen     = 512 // frames kept for resending (peers acknowledge with INPUT.Have)
	minRepeat   = 8   // every FRAMES packet repeats at least the last 8 frames
	maxPerPkt   = 150 // frames per FRAMES packet (7 bytes each)
)

type peer struct {
	ep       proto.Endpoint
	sess     *session
	id       byte
	slots    []byte
	players  []proto.Player
	rel      *proto.Reliable
	lastSeen time.Time
	lastPing time.Time
	inSeq    uint32
	hasIn    bool
	have     uint32    // frames of the current race the peer acknowledged (INPUT.Have)
	haveAt   time.Time // when have last advanced
	done     uint32    // frames the peer has simulated (INPUT.Done, pacing)
	sent     uint32    // frames sent to the peer so far
	ready    bool
	overflow bool
}

type hashRec struct {
	hash uint32
	peer byte
}

type session struct {
	id      byte
	name    string
	created time.Time
	owner   int // peer id, -1 none yet
	peers   map[byte]*peer
	state   byte
	phase   byte
	closing time.Time // non-zero: session ended, lingering to deliver the final messages

	slotOwner  [4]int // peer id or -1
	slotType   [4]byte
	slotPlayer [4]proto.Player

	// match / race
	tickHz    uint16
	race      uint32
	start     time.Time // GO
	nextDue   time.Time // when the next frame is due (70/s schedule, restarted after stalls)
	ticks     int64     // timer ticks handed out in frames so far
	next      uint32    // next frame number
	hist      []proto.Frame
	slotCtl   [4]byte
	events    byte
	pendingAI byte
	endMatch  bool
	stoppedAt time.Time
	hashes    map[uint32]hashRec
}

// Manager owns all server-hosted sessions and their peers.
type Manager struct {
	cfg      Config
	log      *slog.Logger
	t0       time.Time
	mu       sync.Mutex
	sessions map[byte]*session
	peers    map[string]*peer
	nextID   byte
}

// New creates a Manager.
func New(cfg Config) *Manager {
	if cfg.Now == nil {
		cfg.Now = time.Now
	}
	if cfg.Timeout == 0 {
		cfg.Timeout = 15 * time.Second // long: a slow machine (DOS) doesn't poll while loading a track
	}
	if cfg.Resend == 0 {
		cfg.Resend = proto.DefaultResend
	}
	if cfg.FrameRate == 0 {
		cfg.FrameRate = 70
	}
	if cfg.Logger == nil {
		cfg.Logger = slog.Default()
	}
	return &Manager{cfg: cfg, log: cfg.Logger, t0: cfg.Now(), sessions: map[byte]*session{}, peers: map[string]*peer{}}
}

// Create makes an empty session and returns its id (0 when the table is full). The first peer that
// sends HELLO to it becomes the owner.
func (m *Manager) Create(name string) byte {
	m.mu.Lock()
	defer m.mu.Unlock()
	for i := 0; i < maxSessions; i++ {
		m.nextID++
		if m.nextID == 0 {
			m.nextID = 1
		}
		if m.sessions[m.nextID] == nil {
			s := &session{id: m.nextID, name: name, created: m.cfg.Now(), owner: -1,
				peers: map[byte]*peer{}, slotOwner: [4]int{-1, -1, -1, -1}, hashes: map[uint32]hashRec{}}
			m.sessions[s.id] = s
			m.log.Info("session created", "session", s.id, "name", name)
			return s.id
		}
	}
	return 0
}

// Games lists the sessions for the lobby (kind 0).
func (m *Manager) Games() []proto.GameInfo {
	m.mu.Lock()
	defer m.mu.Unlock()
	var out []proto.GameInfo
	for _, s := range m.sessions {
		if !s.closing.IsZero() {
			continue
		}
		n := 0
		for _, o := range s.slotOwner {
			if o >= 0 {
				n++
			}
		}
		out = append(out, proto.GameInfo{ID: uint32(s.id), Name: s.name, Humans: byte(n), Max: 4, State: s.state})
	}
	sort.Slice(out, func(i, j int) bool { return out[i].ID < out[j].ID })
	return out
}

// Exists reports whether a session id is live and joinable.
func (m *Manager) Exists(id byte) bool {
	m.mu.Lock()
	defer m.mu.Unlock()
	s := m.sessions[id]
	return s != nil && s.closing.IsZero()
}

// Handle processes one authority-related datagram (REL, ACK, PING, PONG, INPUT, HASH) from ep.
// It returns false if the packet type is not for the authority.
func (m *Manager) Handle(ep proto.Endpoint, pk proto.Packet) bool {
	switch pk.Type {
	case proto.TRel, proto.TAck, proto.TPing, proto.TPong, proto.TInput, proto.THash:
	default:
		return false
	}
	m.mu.Lock()
	defer m.mu.Unlock()
	now := m.cfg.Now()
	p := m.peers[ep.Key()]
	// A HELLO from a known endpoint with seq 0 after we moved on is a reconnect.
	if pk.Type == proto.TRel && len(pk.Body) >= 3 && pk.Body[2] == proto.MHello {
		if p != nil && pk.Body[0] == 0 && pk.Body[1] == 0 && (p.rel.Expected() > 1 || p.sess.id != pk.Session) {
			m.removePeer(p, "reconnect", now)
			p = nil
		}
		if p == nil {
			m.hello(ep, pk, now)
			return true
		}
	}
	if p == nil {
		return true // unknown sender: ignore
	}
	p.lastSeen = now
	s := p.sess
	switch pk.Type {
	case proto.TRel:
		mt, msg, ok, ack := p.rel.OnRel(pk.Body)
		if ack != nil {
			ep.Send(proto.Build(proto.TAck, s.id, ack), true)
		}
		if ok && s.closing.IsZero() {
			m.message(p, mt, msg, now)
		}
	case proto.TAck:
		if n, err := proto.ParseAck(pk.Body); err == nil {
			p.rel.OnAck(n)
		}
	case proto.TPing:
		ep.Send(proto.Build(proto.TPong, s.id, pk.Body), false)
	case proto.TInput:
		if s.closing.IsZero() {
			m.input(p, pk.Body)
		}
	case proto.THash:
		if s.closing.IsZero() {
			m.hash(p, pk.Body, now)
		}
	}
	return true
}

// Drop removes the peer of a closed endpoint (e.g. WebRTC disconnect).
func (m *Manager) Drop(ep proto.Endpoint) {
	m.mu.Lock()
	defer m.mu.Unlock()
	if p := m.peers[ep.Key()]; p != nil {
		m.removePeer(p, "disconnected", m.cfg.Now())
	}
}

// ---- helpers ------------------------------------------------------------------------------------

func (s *session) humans() int {
	n := 0
	for _, o := range s.slotOwner {
		if o >= 0 {
			n++
		}
	}
	return n
}

func (m *Manager) sendRel(p *peer, mt byte, body []byte, now time.Time) {
	b, ok := p.rel.Send(now, mt, body)
	if !ok {
		p.overflow = true
		return
	}
	p.ep.Send(proto.Build(proto.TRel, p.sess.id, b), true)
}

// broadcast sends a reliable message to every peer except skip (nil: all).
func (m *Manager) broadcast(s *session, skip *peer, mt byte, body []byte, now time.Time) {
	for _, q := range s.peers {
		if q != skip {
			m.sendRel(q, mt, body, now)
		}
	}
}

func (m *Manager) refuseStateless(ep proto.Endpoint, sid byte, reason string) {
	// The client's HELLO is seq 0: acknowledge it and answer with REFUSE as our seq 0. Both are
	// repeated whenever the client resends its HELLO.
	ep.Send(proto.Build(proto.TAck, sid, proto.MarshalAck(1)), true)
	b := append([]byte{0, 0, proto.MRefuse}, proto.MarshalRefuse(reason)...)
	ep.Send(proto.Build(proto.TRel, sid, b), true)
}

func (m *Manager) lobby(s *session) proto.Lobby {
	l := proto.Lobby{State: s.state}
	if s.owner >= 0 {
		l.Owner = byte(s.owner)
	}
	for i := 0; i < 4; i++ {
		si := &l.Slots[i]
		if o := s.slotOwner[i]; o >= 0 {
			p := s.peers[byte(o)]
			si.Type, si.Peer = proto.SlotHuman, byte(o)
			si.Player = s.slotPlayer[i]
			if p != nil && p.ready {
				si.Ready = 1
			}
		} else {
			si.Type = s.slotType[i]
			si.Player = s.slotPlayer[i]
		}
	}
	return l
}

func (m *Manager) sendLobby(s *session, now time.Time) {
	m.broadcast(s, nil, proto.MLobby, m.lobby(s).Marshal(), now)
}

// ---- HELLO --------------------------------------------------------------------------------------

func (m *Manager) hello(ep proto.Endpoint, pk proto.Packet, now time.Time) {
	_, msg, ok, _ := proto.NewReliable(0).OnRel(pk.Body) // seq must be 0
	if !ok {
		return
	}
	h, err := proto.ParseHello(msg)
	if err != nil {
		return
	}
	refuse := func(reason string) {
		m.log.Info("hello refused", "peer", ep.Key(), "reason", reason)
		m.refuseStateless(ep, pk.Session, reason)
	}
	d := &m.cfg.Data
	s := m.sessions[pk.Session]
	switch {
	case h.Protocol < proto.GameVersion:
		refuse("your game is too old - update it")
	case h.Protocol > proto.GameVersion:
		refuse("the server is too old for your game")
	case d.Valid && (h.CRC000 != d.CRC000 || h.CRCDat != d.CRCDat):
		refuse("game data files differ from the server's")
	case s == nil || !s.closing.IsZero():
		refuse("no such game")
	case s.state != stateLobby:
		refuse("match is running")
	case len(h.Players) < 1 || len(h.Players) > 4:
		refuse("bad player count")
	default:
		m.join(s, ep, h, now, refuse)
	}
}

func (m *Manager) join(s *session, ep proto.Endpoint, h proto.Hello, now time.Time, refuse func(string)) {
	var free []int
	for i, o := range s.slotOwner {
		if o < 0 {
			free = append(free, i)
		}
	}
	if len(free) < len(h.Players) {
		refuse("game is full")
		return
	}
	id := byte(0)
	for s.peers[id] != nil {
		id++
	}
	p := &peer{ep: ep, sess: s, id: id, players: h.Players, rel: proto.NewReliable(m.cfg.Resend), lastSeen: now, lastPing: now}
	p.rel.OnRel([]byte{0, 0, proto.MHello}) // consume HELLO's seq 0
	for i := range h.Players {
		sl := free[i]
		s.slotOwner[sl] = int(id)
		s.slotType[sl] = proto.SlotHuman
		s.slotPlayer[sl] = h.Players[i]
		p.slots = append(p.slots, byte(sl))
	}
	s.peers[id] = p
	m.peers[ep.Key()] = p
	if s.owner < 0 {
		s.owner = int(id)
	}
	m.log.Info("peer joined", "session", s.id, "peer", id, "slots", p.slots, "ep", ep.Key())
	ep.Send(proto.Build(proto.TAck, s.id, proto.MarshalAck(1)), true)
	m.sendRel(p, proto.MWelcome, proto.Welcome{Session: s.id, PeerID: id, Slots: p.slots}.Marshal(), now)
	m.sendLobby(s, now)
}

// ---- reliable messages --------------------------------------------------------------------------

func (m *Manager) message(p *peer, mt byte, body []byte, now time.Time) {
	s := p.sess
	owner := int(p.id) == s.owner
	switch mt {
	case proto.MLeave:
		m.removePeer(p, "left", now)
	case proto.MMatch:
		if owner {
			m.onMatch(s, p, body, now)
		}
	case proto.MShopDone:
		sd, err := proto.ParseShopDone(body)
		if err != nil || s.state != stateMatch {
			return
		}
		for _, e := range sd.Entries {
			if e.Slot > 3 || s.slotOwner[e.Slot] != int(p.id) {
				return
			}
		}
		m.broadcast(s, nil, proto.MShopDone, body, now)
	case proto.MRaceSet:
		rs, err := proto.ParseRaceSetup(body)
		if !owner || err != nil || s.state != stateMatch || s.phase != phaseIdle {
			return
		}
		s.race, s.phase = rs.Race, phaseLoading
		s.hist, s.next, s.ticks, s.events, s.endMatch = nil, 0, 0, 0, false
		for _, q := range s.peers {
			q.have, q.done, q.sent = 0, 0, 0
		}
		s.slotCtl = [4]byte{}
		s.hashes = map[uint32]hashRec{}
		for _, q := range s.peers {
			q.ready, q.hasIn = false, false
		}
		m.broadcast(s, nil, proto.MRaceSet, body, now)
	case proto.MReady:
		race, err := proto.ParseRace(body)
		if err != nil || s.phase != phaseLoading || race != s.race {
			return
		}
		p.ready = true
		m.checkGo(s, now)
	case proto.MEvent:
		if owner && s.phase == phaseRacing && len(body) >= 1 {
			s.events |= body[0] & (proto.EvEndRace | proto.EvEndMatch)
		}
	case proto.MRaceDone:
		rd, err := proto.ParseRaceDone(body)
		if err == nil && s.phase == phaseRacing && rd.Race == s.race {
			s.phase = phaseIdle
			s.stoppedAt = now
			for _, q := range s.peers {
				q.ready = false
			}
			if s.endMatch {
				m.endMatch(s, now)
			}
			m.log.Info("race done", "session", s.id, "race", rd.Race, "frames", s.next)
		}
	case proto.MNext:
		if owner && s.phase == phaseIdle && len(body) >= 1 {
			m.broadcast(s, nil, proto.MNext, body, now)
			if body[0] == 1 {
				m.endMatch(s, now)
			}
		}
	case proto.MChat:
		if _, err := proto.ParseChat(body); err == nil {
			m.broadcast(s, nil, proto.MChat, body, now)
		}
	}
}

func (m *Manager) onMatch(s *session, p *peer, body []byte, now time.Time) {
	reject := func(why string) {
		m.log.Info("match rejected", "session", s.id, "why", why)
		m.sendRel(p, proto.MChat, proto.MarshalChat("server: "+why), now)
	}
	mt, err := proto.ParseMatch(body)
	if err != nil || s.state != stateLobby || s.phase != phaseIdle {
		return
	}
	if mt.TickHz == 0 || len(mt.Tracks) == 0 {
		reject("invalid match")
		return
	}
	if d := m.cfg.Data.Tracks; len(d) > 0 {
		for _, t := range mt.Tracks {
			crc, ok := d[strings.ToUpper(t.Name)]
			if !ok {
				reject("unknown track " + t.Name)
				return
			}
			if crc != t.CRC {
				// the CRCs tell an old client/server (whole-file CRC) from a really different track
				reject(fmt.Sprintf("track %s: %08X, server %08X", t.Name, t.CRC, crc))
				return
			}
		}
	}
	s.tickHz, s.state = mt.TickHz, stateMatch
	for i := 0; i < 4; i++ {
		if s.slotOwner[i] < 0 {
			s.slotType[i] = proto.SlotEmpty
			s.slotPlayer[i] = proto.Player{}
			if mt.Slots[i].Type == proto.SlotComputer {
				s.slotType[i] = proto.SlotComputer
				s.slotPlayer[i] = mt.Slots[i].Player
			}
		}
	}
	m.log.Info("match started", "session", s.id, "tracks", len(mt.Tracks), "tick_hz_x100", mt.TickHz)
	m.broadcast(s, nil, proto.MMatch, body, now)
	m.sendLobby(s, now)
}

func (m *Manager) endMatch(s *session, now time.Time) {
	s.state, s.phase = stateLobby, phaseIdle
	for i := 0; i < 4; i++ {
		if s.slotOwner[i] < 0 {
			s.slotType[i] = proto.SlotEmpty
			s.slotPlayer[i] = proto.Player{}
		}
	}
	m.sendLobby(s, now)
}

func (m *Manager) checkGo(s *session, now time.Time) {
	if s.phase != phaseLoading || len(s.peers) == 0 {
		return
	}
	for _, q := range s.peers {
		if !q.ready {
			return
		}
	}
	s.phase = phaseRacing
	s.start, s.nextDue, s.ticks = now, now, 0
	for _, q := range s.peers {
		q.hasIn = false
		q.have, q.done, q.sent, q.haveAt = 0, 0, 0, now
	}
	m.broadcast(s, nil, proto.MGo, proto.MarshalRace(s.race), now)
	m.log.Info("race go", "session", s.id, "race", s.race)
}

// ---- unreliable: input / hash -------------------------------------------------------------------

func (m *Manager) input(p *peer, body []byte) {
	in, err := proto.ParseInput(body)
	if err != nil || (p.hasIn && int32(in.Seq-p.inSeq) <= 0) {
		return
	}
	p.inSeq, p.hasIn = in.Seq, true
	s := p.sess
	if in.Race == s.race && in.Have > p.have && in.Have <= s.next {
		p.have, p.haveAt = in.Have, m.cfg.Now()
	}
	if in.Race == s.race && in.Done > p.done {
		p.done = min(in.Done, s.next)
	}
	for _, e := range in.Entries {
		if e.Slot < 4 && s.slotOwner[e.Slot] == int(p.id) {
			s.slotCtl[e.Slot] = e.Ctl
		}
	}
}

func (m *Manager) hash(p *peer, body []byte, now time.Time) {
	h, err := proto.ParseHash(body)
	s := p.sess
	if err != nil || h.Race != s.race || s.state != stateMatch || s.phase == phaseLoading {
		return
	}
	if s.phase == phaseIdle && (s.stoppedAt.IsZero() || now.Sub(s.stoppedAt) > m.cfg.Timeout) {
		return
	}
	if old, ok := s.hashes[h.Frame]; ok {
		if old.hash != h.Hash {
			m.log.Warn("desync", "session", s.id, "race", h.Race, "frame", h.Frame)
			m.broadcast(s, nil, proto.MDesync, proto.Desync{Race: h.Race, Frame: h.Frame}.Marshal(), now)
			s.phase = phaseIdle
			s.stoppedAt = time.Time{}
		}
		return
	}
	if len(s.hashes) > 256 {
		for f := range s.hashes {
			if f+35*100 < h.Frame {
				delete(s.hashes, f)
			}
		}
	}
	s.hashes[h.Frame] = hashRec{h.Hash, p.id}
}

// ---- removal ------------------------------------------------------------------------------------

func (m *Manager) removePeer(p *peer, why string, now time.Time) {
	s := p.sess
	if m.peers[p.ep.Key()] == p {
		delete(m.peers, p.ep.Key())
	}
	if s.peers[p.id] != p {
		return
	}
	delete(s.peers, p.id)
	m.log.Info("peer left", "session", s.id, "peer", p.id, "why", why)
	var mask byte
	for i := 0; i < 4; i++ {
		if s.slotOwner[i] == int(p.id) {
			mask |= 1 << i
			s.slotOwner[i] = -1
			if s.state == stateMatch {
				s.slotType[i] = proto.SlotComputer // keeps its name as a computer driver
			} else {
				s.slotType[i], s.slotPlayer[i] = proto.SlotEmpty, proto.Player{}
			}
		}
	}
	if !s.closing.IsZero() {
		return
	}
	if int(p.id) == s.owner {
		m.closeSession(s, "the host left", now)
		return
	}
	if len(s.peers) == 0 {
		delete(m.sessions, s.id)
		m.log.Info("session deleted", "session", s.id)
		return
	}
	switch s.phase {
	case phaseIdle:
		m.broadcast(s, nil, proto.MPeerLeft, proto.PeerLeft{Peer: p.id, SlotMask: mask}.Marshal(), now)
	default:
		s.pendingAI |= mask
		m.checkGo(s, now)
	}
	m.sendLobby(s, now)
}

func (m *Manager) closeSession(s *session, why string, now time.Time) {
	s.closing = now.Add(closeGrace)
	s.phase = phaseIdle
	for _, q := range s.peers {
		m.sendRel(q, proto.MRefuse, proto.MarshalRefuse(why), now)
	}
	m.log.Info("session closing", "session", s.id, "why", why)
}
