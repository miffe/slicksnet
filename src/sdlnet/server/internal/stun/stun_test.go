package stun

import (
	"net/netip"
	"testing"

	pstun "github.com/pion/stun/v3"
)

func TestClassifyRespond(t *testing.T) {
	req := pstun.MustBuild(pstun.TransactionID, pstun.BindingRequest)
	if Classify(req.Raw) != Binding {
		t.Fatal("plain binding request not recognised")
	}
	from := netip.MustParseAddrPort("203.0.113.9:4444")
	raw, err := Respond(req.Raw, from)
	if err != nil {
		t.Fatal(err)
	}
	resp := &pstun.Message{Raw: raw}
	if err := resp.Decode(); err != nil || resp.Type != pstun.BindingSuccess || resp.TransactionID != req.TransactionID {
		t.Fatalf("bad response %v %v", err, resp)
	}
	var xa pstun.XORMappedAddress
	if err := xa.GetFrom(resp); err != nil || xa.IP.String() != "203.0.113.9" || xa.Port != 4444 {
		t.Fatalf("xor-mapped %v %v", xa, err)
	}
	ice := pstun.MustBuild(pstun.TransactionID, pstun.BindingRequest, pstun.NewUsername("a:b"))
	if Classify(ice.Raw) != ICE {
		t.Fatal("ICE check must go to the WebRTC stack")
	}
	if Classify([]byte{1, 2, 3}) != Drop {
		t.Fatal("garbage")
	}
}
