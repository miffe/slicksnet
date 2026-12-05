// Package server wires the UDP demultiplexer, STUN responder, lobby, frame authority and WebRTC
// bridge together on one UDP port.
package server

import (
	"context"
	"log/slog"
	"net"
	"net/netip"

	"github.com/pion/ice/v4"

	"slicksnet/internal/authority"
	"slicksnet/internal/lobby"
	"slicksnet/internal/proto"
	"slicksnet/internal/rtc"
	"slicksnet/internal/stun"
)

// Config configures a Server.
type Config struct {
	UDPAddr  string // e.g. ":27651"
	PublicIP string // advertised ICE host IP (optional)
	Loopback bool   // include loopback ICE candidates (tests)
	Auth     authority.Config
	Logger   *slog.Logger
}

// Server is the UDP side of the master server.
type Server struct {
	cfg   Config
	log   *slog.Logger
	conn  *net.UDPConn
	mux   *muxConn
	ice   ice.UDPMux
	Auth  *authority.Manager
	Lobby *lobby.Lobby
	RTC   *rtc.Bridge
}

// New opens the UDP socket and builds all components.
func New(cfg Config) (*Server, error) {
	if cfg.Logger == nil {
		cfg.Logger = slog.Default()
	}
	cfg.Auth.Logger = cfg.Logger
	ua, err := net.ResolveUDPAddr("udp4", cfg.UDPAddr)
	if err != nil {
		return nil, err
	}
	conn, err := net.ListenUDP("udp4", ua)
	if err != nil {
		return nil, err
	}
	_ = conn.SetReadBuffer(1 << 20)
	s := &Server{cfg: cfg, log: cfg.Logger, conn: conn, mux: newMuxConn(conn)}
	s.Auth = authority.New(cfg.Auth)
	s.Lobby = lobby.New(s.Auth, cfg.Logger, nil)
	s.ice = ice.NewUDPMuxDefault(ice.UDPMuxParams{UDPConn: s.mux})
	s.RTC, err = rtc.New(rtc.Config{Mux: s.ice, PublicIP: cfg.PublicIP, Loopback: cfg.Loopback, Handler: s.Lobby, Logger: cfg.Logger})
	if err != nil {
		conn.Close()
		return nil, err
	}
	return s, nil
}

// Addr is the bound UDP address.
func (s *Server) Addr() *net.UDPAddr { return s.conn.LocalAddr().(*net.UDPAddr) }

// Run reads datagrams until ctx is cancelled, then closes everything.
func (s *Server) Run(ctx context.Context) {
	go s.Auth.Run(ctx)
	go func() { <-ctx.Done(); s.conn.Close() }()
	buf := make([]byte, 2048)
	for {
		n, from, err := s.conn.ReadFromUDPAddrPort(buf)
		if err != nil {
			if ctx.Err() != nil {
				break
			}
			continue
		}
		s.demux(buf[:n], from)
	}
	_ = s.ice.Close()
	_ = s.mux.Close()
}

// demux dispatches a datagram by its first byte.
func (s *Server) demux(pkt []byte, from netip.AddrPort) {
	if len(pkt) == 0 {
		return
	}
	b := pkt[0]
	switch {
	case b == proto.Magic:
		if pk, err := proto.Parse(pkt); err == nil {
			s.Lobby.Handle(&udpEndpoint{conn: s.conn, addr: from, key: "udp:" + from.String()}, pk)
		}
	case b <= 3:
		switch stun.Classify(pkt) {
		case stun.Binding:
			if resp, err := stun.Respond(pkt, from); err == nil {
				_, _ = s.conn.WriteToUDPAddrPort(resp, from)
			}
		case stun.ICE:
			s.mux.push(pkt, net.UDPAddrFromAddrPort(from))
		}
	case b >= 0x14 && b <= 0x3F:
		s.mux.push(pkt, net.UDPAddrFromAddrPort(from))
	}
}

type udpEndpoint struct {
	conn *net.UDPConn
	addr netip.AddrPort
	key  string
}

func (e *udpEndpoint) Key() string              { return e.key }
func (e *udpEndpoint) AddrPort() netip.AddrPort { return e.addr }
func (e *udpEndpoint) Send(pkt []byte, _ bool)  { _, _ = e.conn.WriteToUDPAddrPort(pkt, e.addr) }
