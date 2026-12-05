// Package rtc bridges WebRTC data channels into the game protocol. A browser opens a "ctl"
// (reliable, ordered) and a "game" (unordered, maxRetransmits 0) channel; each message is one
// protocol datagram, exactly like a UDP packet. All ICE/DTLS traffic shares the server's single UDP
// port through an ICE UDP mux.
package rtc

import (
	"context"
	"errors"
	"fmt"
	"log/slog"
	"sync"
	"sync/atomic"
	"time"

	"github.com/pion/ice/v4"
	"github.com/pion/webrtc/v4"

	"slicksnet/internal/proto"
)

// Handler receives the protocol datagrams of WebRTC peers.
type Handler interface {
	Handle(ep proto.Endpoint, pk proto.Packet)
	Drop(ep proto.Endpoint)
}

// Config configures a Bridge.
type Config struct {
	Mux      ice.UDPMux // the shared single-port ICE mux
	PublicIP string     // advertised in host candidates (NAT 1:1), optional
	Loopback bool       // include loopback candidates (tests)
	Handler  Handler
	Logger   *slog.Logger
}

// Bridge accepts SDP offers and bridges the resulting connections.
type Bridge struct {
	api atomic.Pointer[webrtc.API] // rebuilt by SetPublicIP; existing connections keep theirs
	cfg Config
	log *slog.Logger
	seq atomic.Uint64
}

// New creates a Bridge.
func New(cfg Config) (*Bridge, error) {
	if cfg.Logger == nil {
		cfg.Logger = slog.Default()
	}
	b := &Bridge{cfg: cfg, log: cfg.Logger}
	b.SetPublicIP(cfg.PublicIP)
	return b, nil
}

// SetPublicIP sets the IPv4 address advertised in ICE host candidates ("" = the interfaces' own).
// Connections created afterwards use it; existing ones are not affected.
func (b *Bridge) SetPublicIP(ip string) {
	se := webrtc.SettingEngine{}
	se.SetICEUDPMux(b.cfg.Mux)
	se.SetNetworkTypes([]webrtc.NetworkType{webrtc.NetworkTypeUDP4})
	se.SetICEMulticastDNSMode(0) // disabled
	se.SetIncludeLoopbackCandidate(b.cfg.Loopback)
	if ip != "" {
		se.SetNAT1To1IPs([]string{ip}, webrtc.ICECandidateTypeHost)
	}
	b.api.Store(webrtc.NewAPI(webrtc.WithSettingEngine(se)))
}

// endpoint is a WebRTC peer as seen by the protocol layer.
type endpoint struct {
	id   string
	out  chan outPkt
	done chan struct{}
	once sync.Once

	mu   sync.Mutex
	ctl  *webrtc.DataChannel
	game *webrtc.DataChannel
}

type outPkt struct {
	data     []byte
	reliable bool
}

func (e *endpoint) Key() string { return "rtc:" + e.id }

// Send queues a datagram; it is dropped when the queue is full (the protocol tolerates loss).
func (e *endpoint) Send(pkt []byte, reliable bool) {
	select {
	case e.out <- outPkt{pkt, reliable}:
	default:
	}
}

func (e *endpoint) close() { e.once.Do(func() { close(e.done) }) }

func (e *endpoint) writer() {
	for {
		select {
		case <-e.done:
			return
		case o := <-e.out:
			e.mu.Lock()
			dc := e.ctl
			if !o.reliable && e.game != nil && e.game.ReadyState() == webrtc.DataChannelStateOpen {
				dc = e.game
			}
			e.mu.Unlock()
			if dc != nil && dc.ReadyState() == webrtc.DataChannelStateOpen {
				_ = dc.Send(o.data)
			}
		}
	}
}

// Offer handles one non-trickle SDP offer and returns the answer once ICE gathering is complete.
func (b *Bridge) Offer(ctx context.Context, offer webrtc.SessionDescription) (*webrtc.SessionDescription, error) {
	pc, err := b.api.Load().NewPeerConnection(webrtc.Configuration{})
	if err != nil {
		return nil, err
	}
	ep := &endpoint{id: fmt.Sprintf("%d", b.seq.Add(1)), out: make(chan outPkt, 512), done: make(chan struct{})}
	go ep.writer()
	cleanup := func() {
		ep.close()
		b.cfg.Handler.Drop(ep)
		_ = pc.Close()
	}

	pc.OnDataChannel(func(dc *webrtc.DataChannel) {
		ep.mu.Lock()
		switch dc.Label() {
		case "ctl":
			ep.ctl = dc
		case "game":
			ep.game = dc
		}
		ep.mu.Unlock()
		dc.OnMessage(func(m webrtc.DataChannelMessage) {
			if pk, err := proto.Parse(m.Data); err == nil {
				b.cfg.Handler.Handle(ep, pk)
			}
		})
	})
	pc.OnConnectionStateChange(func(s webrtc.PeerConnectionState) {
		b.log.Debug("rtc state", "peer", ep.id, "state", s.String())
		switch s {
		case webrtc.PeerConnectionStateFailed, webrtc.PeerConnectionStateClosed, webrtc.PeerConnectionStateDisconnected:
			cleanup()
		}
	})
	// A connection that never gets established must not leak.
	time.AfterFunc(30*time.Second, func() {
		if pc.ConnectionState() != webrtc.PeerConnectionStateConnected {
			cleanup()
		}
	})

	fail := func(err error) (*webrtc.SessionDescription, error) {
		cleanup()
		return nil, err
	}
	if err := pc.SetRemoteDescription(offer); err != nil {
		return fail(err)
	}
	answer, err := pc.CreateAnswer(nil)
	if err != nil {
		return fail(err)
	}
	gathered := webrtc.GatheringCompletePromise(pc)
	if err := pc.SetLocalDescription(answer); err != nil {
		return fail(err)
	}
	select {
	case <-gathered:
	case <-ctx.Done():
		return fail(errors.New("ICE gathering cancelled"))
	case <-time.After(10 * time.Second):
		return fail(errors.New("ICE gathering timed out"))
	}
	b.log.Info("rtc peer", "peer", ep.id)
	return pc.LocalDescription(), nil
}
