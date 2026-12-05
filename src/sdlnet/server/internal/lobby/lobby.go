// Package lobby implements the master server's game list: in-game host registration, server-hosted
// sessions, NAT introductions and the RELAY fallback. It also routes all datagrams of the game
// protocol to the frame authority.
package lobby

import (
	"log/slog"
	"net/netip"
	"sync"
	"time"

	"slicksnet/internal/authority"
	"slicksnet/internal/proto"
)

const (
	hostTTL   = 15 * time.Second
	relayTTL  = 60 * time.Second
	firstHost = 256 // in-game host ids; ids below are server-hosted session ids
	maxRelays = 4096
	maxHosts  = 1024
)

type host struct {
	id       uint32
	ep       proto.AddrEndpoint
	name     string
	humans   byte
	state    byte
	lastSeen time.Time
}

type relayClient struct {
	token    uint32
	ep       proto.Endpoint
	hostID   uint32
	lastSeen time.Time
}

// Lobby routes datagrams and keeps the list of registered in-game hosts.
type Lobby struct {
	auth *authority.Manager
	log  *slog.Logger
	now  func() time.Time

	mu       sync.Mutex
	hosts    map[uint32]*host
	hostByEP map[string]*host
	nextHost uint32
	relays   map[uint32]*relayClient // token -> client
	relayKey map[string]*relayClient // clientKey/hostID -> client
	nextTok  uint32
}

// New creates a Lobby on top of an authority manager. now may be nil.
func New(auth *authority.Manager, log *slog.Logger, now func() time.Time) *Lobby {
	if now == nil {
		now = time.Now
	}
	if log == nil {
		log = slog.Default()
	}
	return &Lobby{auth: auth, log: log, now: now, hosts: map[uint32]*host{}, hostByEP: map[string]*host{},
		nextHost: firstHost, relays: map[uint32]*relayClient{}, relayKey: map[string]*relayClient{}}
}

// Handle processes one decoded datagram from ep.
func (l *Lobby) Handle(ep proto.Endpoint, pk proto.Packet) {
	if l.auth.Handle(ep, pk) {
		return
	}
	switch pk.Type {
	case proto.TList:
		l.onList(ep, pk)
	case proto.TRegister:
		l.onRegister(ep, pk)
	case proto.TCreate:
		l.onCreate(ep, pk)
	case proto.TConnect:
		l.onConnect(ep, pk)
	case proto.TRelay:
		l.onRelay(ep, pk)
	}
}

// Drop forgets an endpoint that went away.
func (l *Lobby) Drop(ep proto.Endpoint) { l.auth.Drop(ep) }

func (l *Lobby) expire(now time.Time) {
	for id, h := range l.hosts {
		if now.Sub(h.lastSeen) > hostTTL {
			delete(l.hosts, id)
			delete(l.hostByEP, h.ep.Key())
			l.log.Info("host expired", "game", id, "name", h.name)
		}
	}
	for t, c := range l.relays {
		if now.Sub(c.lastSeen) > relayTTL {
			delete(l.relays, t)
			delete(l.relayKey, relayKeyOf(c.ep, c.hostID))
		}
	}
}

func relayKeyOf(ep proto.Endpoint, hostID uint32) string {
	return ep.Key() + "/" + proto.Itoa(hostID)
}

// Games returns the current list: server-hosted sessions then registered in-game hosts.
func (l *Lobby) Games() []proto.GameInfo {
	out := l.auth.Games()
	l.mu.Lock()
	defer l.mu.Unlock()
	l.expire(l.now())
	var hs []proto.GameInfo
	for _, h := range l.hosts {
		a := h.ep.AddrPort()
		gi := proto.GameInfo{ID: h.id, Name: h.name, Humans: h.humans, Max: 4, State: h.state, Kind: 1, Port: a.Port()}
		if a.Addr().Is4() || a.Addr().Is4In6() {
			gi.IP = a.Addr().Unmap().As4()
		}
		hs = append(hs, gi)
	}
	// stable order by id
	for i := 1; i < len(hs); i++ {
		for j := i; j > 0 && hs[j].ID < hs[j-1].ID; j-- {
			hs[j], hs[j-1] = hs[j-1], hs[j]
		}
	}
	return append(out, hs...)
}

func (l *Lobby) onList(ep proto.Endpoint, pk proto.Packet) {
	nonce, err := proto.ParseU32(pk.Body)
	if err != nil {
		return
	}
	games := l.Games()
	for first := true; first || len(games) > 0; first = false {
		n := min(len(games), proto.MaxGamesPerListed)
		ep.Send(proto.Build(proto.TListed, 0, proto.Listed{Nonce: nonce, Games: games[:n]}.Marshal()), true)
		games = games[n:]
	}
}

func (l *Lobby) onRegister(ep proto.Endpoint, pk proto.Packet) {
	ae, ok := ep.(proto.AddrEndpoint)
	reg, err := proto.ParseRegister(pk.Body)
	if !ok || err != nil {
		return
	}
	l.mu.Lock()
	defer l.mu.Unlock()
	now := l.now()
	l.expire(now)
	h := l.hostByEP[ep.Key()]
	if h == nil {
		if len(l.hosts) >= maxHosts {
			return
		}
		h = &host{id: l.nextHost, ep: ae}
		l.nextHost++
		l.hosts[h.id] = h
		l.hostByEP[ep.Key()] = h
		l.log.Info("host registered", "game", h.id, "name", reg.Name, "addr", ae.AddrPort())
	}
	h.name, h.humans, h.state, h.lastSeen = reg.Name, reg.Humans, reg.State, now
}

func (l *Lobby) onCreate(ep proto.Endpoint, pk proto.Packet) {
	name, err := proto.ParseCreate(pk.Body)
	if err != nil {
		return
	}
	id := l.auth.Create(name)
	ep.Send(proto.Build(proto.TCreated, id, []byte{id}), true)
}

func (l *Lobby) onConnect(ep proto.Endpoint, pk proto.Packet) {
	gid, err := proto.ParseU32(pk.Body)
	if err != nil {
		return
	}
	if gid < firstHost { // server-hosted: the game id is the session id
		id := byte(gid)
		if gid == 0 || gid > 255 || !l.auth.Exists(id) {
			id = 0
		}
		ep.Send(proto.Build(proto.TCreated, id, []byte{id}), true)
		return
	}
	l.mu.Lock()
	defer l.mu.Unlock()
	l.expire(l.now())
	h := l.hosts[gid]
	ce, ok := ep.(proto.AddrEndpoint)
	if h == nil || !ok { // unknown game, or a WebRTC client (it can only use RELAY)
		return
	}
	intro := func(to proto.Endpoint, other netip.AddrPort) {
		var m proto.Introduce
		if other.Addr().Is4() || other.Addr().Is4In6() {
			m.IP = other.Addr().Unmap().As4()
		}
		m.Port = other.Port()
		to.Send(proto.Build(proto.TIntroduce, 0, m.Marshal()), true)
	}
	intro(ce, h.ep.AddrPort())
	intro(h.ep, ce.AddrPort())
	l.log.Info("introduced", "game", gid, "client", ce.AddrPort(), "host", h.ep.AddrPort())
}

// onRelay forwards between clients and in-game hosts. Towards the host the u32 of RELAY is a
// client token allocated here (the host replies with the same token); towards clients it is the
// game id.
func (l *Lobby) onRelay(ep proto.Endpoint, pk proto.Packet) {
	rl, err := proto.ParseRelay(pk.Body)
	if err != nil || len(rl.Packet) < proto.HdrLen || rl.Packet[0] != proto.Magic {
		return
	}
	l.mu.Lock()
	defer l.mu.Unlock()
	now := l.now()
	l.expire(now)
	if h := l.hostByEP[ep.Key()]; h != nil { // host -> client
		c := l.relays[rl.ID]
		if c == nil || c.hostID != h.id {
			return
		}
		c.lastSeen = now
		c.ep.Send(proto.Build(proto.TRelay, 0, proto.Relay{ID: h.id, Packet: rl.Packet}.Marshal()), proto.IsReliableType(rl.Packet[2]))
		return
	}
	h := l.hosts[rl.ID] // client -> host
	if h == nil {
		return
	}
	key := relayKeyOf(ep, h.id)
	c := l.relayKey[key]
	if c == nil {
		if len(l.relays) >= maxRelays {
			return
		}
		l.nextTok++
		c = &relayClient{token: l.nextTok, ep: ep, hostID: h.id}
		l.relays[c.token] = c
		l.relayKey[key] = c
		l.log.Info("relay client", "game", h.id, "client", ep.Key(), "token", c.token)
	}
	c.ep, c.lastSeen = ep, now
	h.ep.Send(proto.Build(proto.TRelay, 0, proto.Relay{ID: c.token, Packet: rl.Packet}.Marshal()), true)
}
