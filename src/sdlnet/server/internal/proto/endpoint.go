package proto

import "net/netip"

// Endpoint is one remote end that protocol datagrams can be sent to: a UDP address or a WebRTC
// connection. Implementations must make Send non-blocking (drop when congested): the protocol
// tolerates loss.
type Endpoint interface {
	// Key uniquely identifies the endpoint ("udp:1.2.3.4:5" or "rtc:id").
	Key() string
	// Send transmits one complete datagram. reliable is a hint for transports with channels
	// (WebRTC): true for REL/ACK/control traffic, false for FRAMES/INPUT/PING.
	Send(pkt []byte, reliable bool)
}

// AddrEndpoint is implemented by endpoints that have a public UDP address (not WebRTC).
type AddrEndpoint interface {
	Endpoint
	AddrPort() netip.AddrPort
}

// IsReliableType reports whether a datagram type is control traffic (sent on the reliable
// WebRTC channel).
func IsReliableType(t byte) bool { return t == TRel || t == TAck || t >= TList }
