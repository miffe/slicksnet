// Package stun answers plain RFC 5389 Binding requests so clients can learn their public address.
// ICE connectivity checks (Binding requests carrying USERNAME) belong to the WebRTC stack.
package stun

import (
	"net"
	"net/netip"

	pstun "github.com/pion/stun/v3"
)

// Kind classifies a datagram whose first byte is 0x00-0x03.
type Kind int

const (
	Drop    Kind = iota // not a usable STUN message
	Binding             // plain Binding request: answer with Respond
	ICE                 // ICE connectivity check or other STUN traffic for the WebRTC stack
)

// Classify inspects a STUN datagram.
func Classify(pkt []byte) Kind {
	if !pstun.IsMessage(pkt) {
		return Drop
	}
	m := &pstun.Message{Raw: append([]byte(nil), pkt...)}
	if err := m.Decode(); err != nil {
		return Drop
	}
	if m.Type != pstun.BindingRequest || m.Contains(pstun.AttrUsername) {
		return ICE
	}
	return Binding
}

// Respond builds the Binding success response for pkt as received from addr.
func Respond(pkt []byte, from netip.AddrPort) ([]byte, error) {
	req := &pstun.Message{Raw: append([]byte(nil), pkt...)}
	if err := req.Decode(); err != nil {
		return nil, err
	}
	ip := net.IP(from.Addr().Unmap().AsSlice())
	resp, err := pstun.Build(
		pstun.NewTransactionIDSetter(req.TransactionID),
		pstun.BindingSuccess,
		&pstun.XORMappedAddress{IP: ip, Port: int(from.Port())},
		pstun.Fingerprint,
	)
	if err != nil {
		return nil, err
	}
	return resp.Raw, nil
}
