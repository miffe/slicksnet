package server

import (
	"bytes"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"testing"
	"time"

	"github.com/pion/webrtc/v4"

	"slicksnet/internal/proto"
	"slicksnet/internal/web"
)

// A Go WebRTC client talks to /api/rtc and the real UDP mux, then plays the protocol over the
// data channels: CREATE, HELLO -> WELCOME, and GET /api/games shows the session.
func TestWebRTCBridge(t *testing.T) {
	s := startServer(t, 5*time.Second)
	hs := httptest.NewServer(web.Handler(web.Config{Name: "t", Games: s.Lobby, RTC: s.RTC}))
	defer hs.Close()

	se := webrtc.SettingEngine{}
	se.SetIncludeLoopbackCandidate(true)
	se.SetICEMulticastDNSMode(0)
	api := webrtc.NewAPI(webrtc.WithSettingEngine(se))
	pc, err := api.NewPeerConnection(webrtc.Configuration{})
	if err != nil {
		t.Fatal(err)
	}
	defer pc.Close()
	ctl, err := pc.CreateDataChannel("ctl", nil)
	if err != nil {
		t.Fatal(err)
	}
	unordered, zero := false, uint16(0)
	game, err := pc.CreateDataChannel("game", &webrtc.DataChannelInit{Ordered: &unordered, MaxRetransmits: &zero})
	if err != nil {
		t.Fatal(err)
	}
	offer, err := pc.CreateOffer(nil)
	if err != nil {
		t.Fatal(err)
	}
	gathered := webrtc.GatheringCompletePromise(pc)
	if err := pc.SetLocalDescription(offer); err != nil {
		t.Fatal(err)
	}
	<-gathered
	body, _ := json.Marshal(pc.LocalDescription())
	resp, err := http.Post(hs.URL+"/api/rtc", "application/json", bytes.NewReader(body))
	if err != nil || resp.StatusCode != 200 {
		t.Fatalf("POST /api/rtc: %v %v", err, resp)
	}
	var answer webrtc.SessionDescription
	if err := json.NewDecoder(resp.Body).Decode(&answer); err != nil || answer.Type != webrtc.SDPTypeAnswer {
		t.Fatalf("answer %v %+v", err, answer)
	}
	resp.Body.Close()

	opened := make(chan struct{}, 2)
	ctl.OnOpen(func() { opened <- struct{}{} })
	game.OnOpen(func() { opened <- struct{}{} })
	c := newClient(t, func(b []byte) {
		if ctl.ReadyState() == webrtc.DataChannelStateOpen {
			_ = ctl.Send(b)
		}
	})
	defer c.close()
	c.pings.Store(false)
	ctl.OnMessage(func(m webrtc.DataChannelMessage) { c.feed(m.Data) })
	game.OnMessage(func(m webrtc.DataChannelMessage) { c.feed(m.Data) })
	if err := pc.SetRemoteDescription(answer); err != nil {
		t.Fatal(err)
	}
	for i := 0; i < 2; i++ {
		select {
		case <-opened:
		case <-time.After(10 * time.Second):
			t.Fatal("data channels did not open")
		}
	}

	id := c.create("web game")
	w := c.hello(id, "webby")
	if w.Session != id || w.PeerID != 0 || len(w.Slots) != 1 {
		t.Fatalf("welcome %+v", w)
	}
	lastLobby(t, c, 1)

	r, err := http.Get(hs.URL + "/api/games")
	if err != nil {
		t.Fatal(err)
	}
	defer r.Body.Close()
	var out struct {
		Games []web.GameJSON `json:"games"`
	}
	if err := json.NewDecoder(r.Body).Decode(&out); err != nil || len(out.Games) != 1 || out.Games[0].Name != "web game" || out.Games[0].Humans != 1 {
		t.Fatalf("/api/games %v %+v", err, out)
	}
	// unreliable replies come back on the "game" channel too
	c.send(proto.Build(proto.TPing, id, proto.MarshalU32(7)))
	c.expectOther(proto.TPong)
}
