package proto

import (
	"encoding/binary"
	"time"
)

// DefaultResend is the resend interval of the reliable channel.
const DefaultResend = 200 * time.Millisecond

// MaxPending bounds the unacknowledged queue; beyond it the peer is considered dead.
const MaxPending = 512

type relMsg struct {
	seq  uint16
	body []byte // seq + mtype + body (the REL packet body)
}

// Reliable is one end of the ordered reliable channel: cumulative ACKs, resend-all every interval,
// in-order delivery only. It does no I/O; callers wrap the returned REL / ACK bodies in datagrams.
type Reliable struct {
	resend   time.Duration
	nextSeq  uint16
	expected uint16
	pending  []relMsg
	lastTx   time.Time
}

// NewReliable returns a channel with sequence numbers starting at 0.
func NewReliable(resend time.Duration) *Reliable {
	if resend <= 0 {
		resend = DefaultResend
	}
	return &Reliable{resend: resend}
}

// Send queues a message and returns the REL body to transmit now. ok is false when the queue is
// full (the peer is not acknowledging anything).
func (c *Reliable) Send(now time.Time, mtype byte, body []byte) (relBody []byte, ok bool) {
	if len(c.pending) >= MaxPending {
		return nil, false
	}
	b := make([]byte, 3, 3+len(body))
	binary.LittleEndian.PutUint16(b, c.nextSeq)
	b[2] = mtype
	b = append(b, body...)
	if len(c.pending) == 0 {
		c.lastTx = now
	}
	c.pending = append(c.pending, relMsg{c.nextSeq, b})
	c.nextSeq++
	return b, true
}

// Resend returns the REL bodies to retransmit (all unacknowledged, in order) if the interval has
// elapsed since the last transmission, else nil.
func (c *Reliable) Resend(now time.Time) [][]byte {
	if len(c.pending) == 0 || now.Sub(c.lastTx) < c.resend {
		return nil
	}
	c.lastTx = now
	out := make([][]byte, len(c.pending))
	for i, m := range c.pending {
		out[i] = m.body
	}
	return out
}

// OnRel processes a received REL body. It returns the delivered message (if in order) and always the
// ACK body to answer with.
func (c *Reliable) OnRel(body []byte) (mtype byte, msg []byte, delivered bool, ack []byte) {
	if len(body) < 3 {
		return 0, nil, false, nil
	}
	seq := binary.LittleEndian.Uint16(body)
	if seq == c.expected {
		c.expected++
		mtype, msg, delivered = body[2], body[3:], true
	}
	return mtype, msg, delivered, MarshalAck(c.expected)
}

// OnAck processes a cumulative ACK.
func (c *Reliable) OnAck(next uint16) {
	i := 0
	for i < len(c.pending) && int16(next-c.pending[i].seq) > 0 {
		i++
	}
	c.pending = c.pending[i:]
}

// Pending returns the number of unacknowledged messages.
func (c *Reliable) Pending() int { return len(c.pending) }

// Expected returns the next sequence number the receiver side wants.
func (c *Reliable) Expected() uint16 { return c.expected }
