package server

import (
	"io"
	"log/slog"
	"net"
	"sync"
	"sync/atomic"
	"testing"
	"time"

	"slicksnet/internal/authority"
	"slicksnet/internal/proto"
)

const (
	testCRC000 = 0x11111111
	testCRCDat = 0x22222222
	trackCRC   = 0x33333333
)

// startServer runs a real server on 127.0.0.1 with random UDP port.
func startServer(t *testing.T, timeout time.Duration) *Server {
	t.Helper()
	s, err := New(Config{Logger: slog.New(slog.NewTextHandler(io.Discard, nil)), UDPAddr: "127.0.0.1:0", Loopback: true, Auth: authority.Config{
		Timeout: timeout,
		Data:    authority.Data{CRC000: testCRC000, CRCDat: testCRCDat, Valid: true, Tracks: map[string]uint32{"DEMO": trackCRC}},
	}})
	if err != nil {
		t.Fatal(err)
	}
	ctx, cancel := cancelCtx()
	done := make(chan struct{})
	go func() { s.Run(ctx); close(done) }()
	t.Cleanup(func() { cancel(); <-done })
	return s
}

type relm struct {
	mt   byte
	body []byte
}

// tclient is a protocol client over any transport (UDP socket or WebRTC channel).
type tclient struct {
	t       *testing.T
	send    func([]byte)
	mu      sync.Mutex
	rel     *proto.Reliable
	session byte
	msgs    chan relm
	other   chan proto.Packet
	frames  chan proto.Frames
	stop    chan struct{}
	pings   atomic.Bool
}

func newClient(t *testing.T, send func([]byte)) *tclient {
	c := &tclient{t: t, send: send, rel: proto.NewReliable(100 * time.Millisecond), msgs: make(chan relm, 256),
		other: make(chan proto.Packet, 256), frames: make(chan proto.Frames, 4096), stop: make(chan struct{})}
	c.pings.Store(true)
	go func() {
		tk := time.NewTicker(40 * time.Millisecond)
		n := 0
		for {
			select {
			case <-c.stop:
				return
			case <-tk.C:
				c.mu.Lock()
				for _, b := range c.rel.Resend(time.Now()) {
					c.send(proto.Build(proto.TRel, c.session, b))
				}
				ping := c.pings.Load()
				c.mu.Unlock()
				if n++; ping && n%3 == 0 {
					c.send(proto.Build(proto.TPing, c.session, proto.MarshalU32(1)))
				}
			}
		}
	}()
	return c
}

func (c *tclient) close() {
	select {
	case <-c.stop:
	default:
		close(c.stop)
	}
}

// feed handles one received datagram.
func (c *tclient) feed(data []byte) {
	pk, err := proto.Parse(data)
	if err != nil {
		return
	}
	switch pk.Type {
	case proto.TRel:
		c.mu.Lock()
		mt, msg, ok, ack := c.rel.OnRel(pk.Body)
		c.mu.Unlock()
		c.send(proto.Build(proto.TAck, c.session, ack))
		if ok {
			c.msgs <- relm{mt, append([]byte(nil), msg...)}
		}
	case proto.TAck:
		n, _ := proto.ParseAck(pk.Body)
		c.mu.Lock()
		c.rel.OnAck(n)
		c.mu.Unlock()
	case proto.TFrames:
		if f, err := proto.ParseFrames(pk.Body); err == nil {
			c.frames <- f
		}
	default:
		pk.Body = append([]byte(nil), pk.Body...)
		c.other <- pk
	}
}

func (c *tclient) sendRel(mt byte, body []byte) {
	c.mu.Lock()
	b, _ := c.rel.Send(time.Now(), mt, body)
	c.mu.Unlock()
	c.send(proto.Build(proto.TRel, c.session, b))
}

// expect waits for the next reliable message of type mt, skipping others.
func (c *tclient) expect(mt byte) []byte {
	c.t.Helper()
	to := time.After(3 * time.Second)
	for {
		select {
		case m := <-c.msgs:
			if m.mt == mt {
				return m.body
			}
		case <-to:
			c.t.Fatalf("timeout waiting for reliable message 0x%02x", mt)
		}
	}
}

// expectOther waits for a non-reliable packet of the given type.
func (c *tclient) expectOther(typ byte) proto.Packet {
	c.t.Helper()
	to := time.After(3 * time.Second)
	for {
		select {
		case p := <-c.other:
			if p.Type == typ {
				return p
			}
		case <-to:
			c.t.Fatalf("timeout waiting for packet 0x%02x", typ)
		}
	}
}

func (c *tclient) hello(session byte, names ...string) proto.Welcome {
	c.t.Helper()
	c.session = session
	h := proto.Hello{Protocol: proto.GameVersion, CRC000: testCRC000, CRCDat: testCRCDat}
	for _, n := range names {
		h.Players = append(h.Players, proto.MakePlayer(n))
	}
	c.sendRel(proto.MHello, h.Marshal())
	for {
		to := time.After(3 * time.Second)
		select {
		case m := <-c.msgs:
			switch m.mt {
			case proto.MWelcome:
				w, err := proto.ParseWelcome(m.body)
				if err != nil {
					c.t.Fatal(err)
				}
				return w
			case proto.MRefuse:
				r, _ := proto.ParseRefuse(m.body)
				c.t.Fatalf("refused: %s", r)
			}
		case <-to:
			c.t.Fatal("no WELCOME")
		}
	}
}

// udpClient connects a client by UDP to the server.
func udpClient(t *testing.T, s *Server) *tclient {
	t.Helper()
	conn, err := net.DialUDP("udp4", nil, s.Addr())
	if err != nil {
		t.Fatal(err)
	}
	c := newClient(t, func(b []byte) { _, _ = conn.Write(b) })
	go func() {
		buf := make([]byte, 2048)
		for {
			n, err := conn.Read(buf)
			if err != nil {
				return
			}
			c.feed(buf[:n])
		}
	}()
	t.Cleanup(func() { c.close(); conn.Close() })
	return c
}

// create makes a server-hosted session via CREATE and returns its id.
func (c *tclient) create(name string) byte {
	c.t.Helper()
	c.send(proto.Build(proto.TCreate, 0, proto.MarshalCreate(name)))
	p := c.expectOther(proto.TCreated)
	if p.Body[0] == 0 {
		c.t.Fatal("CREATED 0")
	}
	return p.Body[0]
}
