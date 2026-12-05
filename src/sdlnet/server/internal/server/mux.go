package server

import (
	"net"
	"sync"
	"time"
)

// muxConn is a virtual net.PacketConn fed by the demultiplexer with the ICE/DTLS datagrams and
// writing through the real UDP socket. pion's ICE UDP mux reads from it.
type muxConn struct {
	real *net.UDPConn
	in   chan datagram
	done chan struct{}
	once sync.Once
}

type datagram struct {
	data []byte
	from *net.UDPAddr
}

func newMuxConn(real *net.UDPConn) *muxConn {
	return &muxConn{real: real, in: make(chan datagram, 2048), done: make(chan struct{})}
}

// push queues a datagram for the mux (dropped when the queue is full).
func (c *muxConn) push(data []byte, from *net.UDPAddr) {
	select {
	case c.in <- datagram{append([]byte(nil), data...), from}:
	default:
	}
}

func (c *muxConn) ReadFrom(p []byte) (int, net.Addr, error) {
	select {
	case d := <-c.in:
		return copy(p, d.data), d.from, nil
	case <-c.done:
		return 0, nil, net.ErrClosed
	}
}

func (c *muxConn) WriteTo(p []byte, addr net.Addr) (int, error) { return c.real.WriteTo(p, addr) }
func (c *muxConn) Close() error                                 { c.once.Do(func() { close(c.done) }); return nil }
func (c *muxConn) LocalAddr() net.Addr                          { return c.real.LocalAddr() }
func (c *muxConn) SetDeadline(time.Time) error                  { return nil }
func (c *muxConn) SetReadDeadline(time.Time) error              { return nil }
func (c *muxConn) SetWriteDeadline(time.Time) error             { return nil }
