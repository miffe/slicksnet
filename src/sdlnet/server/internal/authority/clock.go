package authority

import (
	"context"
	"time"

	"slicksnet/internal/proto"
)

// Run drives timers (frame clock, resends, pings, timeouts) until ctx is cancelled.
func (m *Manager) Run(ctx context.Context) {
	t := time.NewTicker(4 * time.Millisecond)
	defer t.Stop()
	for {
		select {
		case <-ctx.Done():
			return
		case <-t.C:
			m.Step(m.cfg.Now())
		}
	}
}

// NextDT advances the tick accumulator by one frame: hz100 is tick_hz_x100 and rate the frame
// rate. It returns the whole ticks of this frame (floor of the accumulated ticks).
func NextDT(acc *int, hz100 uint16, rate int) int {
	*acc += int(hz100)
	dt := *acc / (rate * 100)
	*acc -= dt * rate * 100
	return dt
}

// Step performs all time based work for time now.
func (m *Manager) Step(now time.Time) {
	m.mu.Lock()
	defer m.mu.Unlock()
	for id, s := range m.sessions {
		if !s.closing.IsZero() {
			for _, q := range s.peers {
				m.resend(q, now)
			}
			if now.After(s.closing) {
				for _, q := range s.peers {
					delete(m.peers, q.ep.Key())
				}
				delete(m.sessions, id)
				m.log.Info("session deleted", "session", id)
			}
			continue
		}
		if len(s.peers) == 0 {
			if now.Sub(s.created) > emptyTTL {
				delete(m.sessions, id)
				m.log.Info("empty session expired", "session", id)
			}
			continue
		}
		for _, q := range s.peers {
			switch {
			case q.overflow:
				m.removePeer(q, "unresponsive", now)
			case now.Sub(q.lastSeen) > m.cfg.Timeout:
				m.removePeer(q, "timeout", now)
			}
		}
		if s.peers == nil || m.sessions[id] != s || !s.closing.IsZero() {
			continue
		}
		for _, q := range s.peers {
			m.resend(q, now)
			if now.Sub(q.lastPing) >= time.Second {
				q.lastPing = now
				ms := uint32(now.Sub(m.t0) / time.Millisecond)
				q.ep.Send(proto.Build(proto.TPing, s.id, proto.MarshalU32(ms)), false)
			}
		}
		if s.phase == phaseRacing {
			m.frames(s, now)
		}
	}
}

func (m *Manager) resend(q *peer, now time.Time) {
	for _, b := range q.rel.Resend(now) {
		q.ep.Send(proto.Build(proto.TRel, q.sess.id, b), true)
	}
}

// frames emits all frames that are due and sends one FRAMES packet with the newest 8.
func (m *Manager) frames(s *session, now time.Time) {
	rate := m.cfg.FrameRate
	due := int(now.Sub(s.start) * time.Duration(rate) / time.Second)
	if due-s.issued > rate { // more than a second behind: do not burst, skip ahead
		s.issued = due - rate
	}
	emitted := false
	for s.issued < due {
		s.issued++
		dt := NextDT(&s.acc, s.tickHz, rate)
		if dt < 1 { // clock slower than the frame rate: no frame this time
			continue
		}
		if dt > 45 {
			dt = 45
		}
		f := proto.Frame{DT: byte(dt), Events: s.events, AIMask: s.pendingAI}
		for i := 0; i < 4; i++ {
			if s.slotOwner[i] >= 0 {
				f.Ctl[i] = s.slotCtl[i]
			}
		}
		if s.pendingAI != 0 {
			for i := 0; i < 4; i++ {
				if s.pendingAI&(1<<i) != 0 {
					s.slotCtl[i] = 0
				}
			}
		}
		if s.events&proto.EvEndMatch != 0 {
			s.endMatch = true
		}
		s.events, s.pendingAI = 0, 0
		s.hist = append(s.hist, f)
		if len(s.hist) > histLen {
			s.hist = s.hist[1:]
		}
		s.next++
		emitted = true
	}
	if !emitted {
		return
	}
	pk := proto.Frames{Race: s.race, First: s.next - uint32(len(s.hist)), Frames: s.hist}
	data := proto.Build(proto.TFrames, s.id, pk.Marshal())
	for _, q := range s.peers {
		q.ep.Send(data, false)
	}
}
