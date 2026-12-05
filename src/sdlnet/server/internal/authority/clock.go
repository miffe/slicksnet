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

// MaxLead is how many frames the slowest peer may be behind before no new frame is made.
const MaxLead = 4

// DTForTicks returns the dt of the next frame: the timer ticks elapsed in real time since GO
// (hz100 = tick_hz_x100) minus the ticks already handed out; 0 = no whole tick yet.
func DTForTicks(elapsed time.Duration, hz100 uint16, issued int64) int64 {
	return int64(elapsed)*int64(hz100)/(100*int64(time.Second)) - issued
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

// frames makes the next frame when it is due: at most FrameRate per second, and only while every
// peer that sends inputs has simulated all but MaxLead frames (the slowest machine sets the pace,
// like the original game on a slow PC). dt = timer ticks elapsed in real time since the previous
// frame (1..45; a longer stall slows the race down instead of jumping). Then every peer gets the
// frames it has not been sent yet plus the last 8, or from its acknowledgement when that is stuck.
func (m *Manager) frames(s *session, now time.Time) {
	made := false
	if !now.Before(s.nextDue) {
		lagging := false
		for _, q := range s.peers {
			if q.hasIn && s.next-q.done > MaxLead {
				lagging = true
			}
		}
		dt := DTForTicks(now.Sub(s.start), s.tickHz, s.ticks)
		if !lagging && dt >= 1 {
			if dt > 45 {
				s.ticks += dt - 45 // drop the rest: the race runs slower
				dt = 45
			}
			s.ticks += dt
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
			s.nextDue = s.nextDue.Add(time.Second / time.Duration(m.cfg.FrameRate))
			if now.Sub(s.nextDue) > 100*time.Millisecond {
				s.nextDue = now // stalled (pacing): restart the schedule instead of bursting
			}
			made = true
		}
	}
	oldest := s.next - uint32(len(s.hist))
	for _, q := range s.peers {
		first := q.sent
		if q.have < q.sent && now.Sub(q.haveAt) > 200*time.Millisecond {
			first, q.haveAt = q.have, now // its acknowledgement is stuck: resend from there
		} else if !made {
			continue
		}
		if s.next-first < minRepeat {
			first = s.next - min(s.next, minRepeat)
		}
		if int32(first-oldest) < 0 {
			first = oldest
		}
		n := min(s.next-first, maxPerPkt)
		if n == 0 {
			continue
		}
		pk := proto.Frames{Race: s.race, First: first, Frames: s.hist[first-oldest : first-oldest+n]}
		q.ep.Send(proto.Build(proto.TFrames, s.id, pk.Marshal()), false)
		q.sent = max(q.sent, first+n)
	}
}
