package server

import (
	"net"
	"testing"
	"time"

	pstun "github.com/pion/stun/v3"

	"slicksnet/internal/proto"
)

func TestSTUNOnGamePort(t *testing.T) {
	s := startServer(t, 5*time.Second)
	conn, err := net.DialUDP("udp4", nil, s.Addr())
	if err != nil {
		t.Fatal(err)
	}
	defer conn.Close()
	c, err := pstun.NewClient(conn)
	if err != nil {
		t.Fatal(err)
	}
	defer c.Close()
	var got pstun.XORMappedAddress
	req := pstun.MustBuild(pstun.TransactionID, pstun.BindingRequest)
	var cbErr error
	if err := c.Do(req, func(r pstun.Event) {
		if r.Error != nil {
			cbErr = r.Error
			return
		}
		cbErr = got.GetFrom(r.Message)
	}); err != nil {
		t.Fatal(err)
	}
	if cbErr != nil {
		t.Fatal(cbErr)
	}
	if got.IP.String() != "127.0.0.1" || got.Port != conn.LocalAddr().(*net.UDPAddr).Port {
		t.Fatalf("XOR-MAPPED-ADDRESS %v, local %v", got, conn.LocalAddr())
	}
}

// Real sockets: REGISTER, LIST, CONNECT -> INTRODUCE to both, RELAY both ways.
func TestLobbyOverUDP(t *testing.T) {
	s := startServer(t, 5*time.Second)
	host, cl := udpClient(t, s), udpClient(t, s)
	host.pings.Store(false)
	cl.pings.Store(false)
	host.send(proto.Build(proto.TRegister, 0, proto.Register{Name: "lan party", Humans: 1}.Marshal()))
	time.Sleep(100 * time.Millisecond)
	cl.send(proto.Build(proto.TList, 0, proto.MarshalU32(5)))
	l, _ := proto.ParseListed(cl.expectOther(proto.TListed).Body)
	if len(l.Games) != 1 || l.Games[0].Name != "lan party" || l.Games[0].Kind != 1 {
		t.Fatalf("%+v", l)
	}
	cl.send(proto.Build(proto.TConnect, 0, proto.MarshalU32(l.Games[0].ID)))
	ci, _ := proto.ParseIntroduce(cl.expectOther(proto.TIntroduce).Body)
	hi, _ := proto.ParseIntroduce(host.expectOther(proto.TIntroduce).Body)
	if ci.IP != [4]byte{127, 0, 0, 1} || ci.Port == 0 || hi.IP != [4]byte{127, 0, 0, 1} || ci.Port == hi.Port {
		t.Fatalf("introductions %+v %+v", ci, hi)
	}
	inner := proto.Build(proto.TPing, 0, proto.MarshalU32(99))
	cl.send(proto.Build(proto.TRelay, 0, proto.Relay{ID: l.Games[0].ID, Packet: inner}.Marshal()))
	r, _ := proto.ParseRelay(host.expectOther(proto.TRelay).Body)
	if string(r.Packet) != string(inner) {
		t.Fatal("relay payload")
	}
	pong := proto.Build(proto.TPong, 0, proto.MarshalU32(99))
	host.send(proto.Build(proto.TRelay, 0, proto.Relay{ID: r.ID, Packet: pong}.Marshal()))
	back, _ := proto.ParseRelay(cl.expectOther(proto.TRelay).Body)
	if back.ID != l.Games[0].ID || string(back.Packet) != string(pong) {
		t.Fatalf("relay back %+v", back)
	}
}
