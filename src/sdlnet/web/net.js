// net.js - Emscripten JS library: the web build's network = WebRTC data channels to the master server
// (the page's own origin). plat_net.c (__EMSCRIPTEN__) calls these. Two channels carry the game
// protocol's datagrams unchanged: "ctl" (reliable, ordered: reliable messages) and "game" (unordered,
// no retransmits: frames, inputs, pings). See notes/protocol.md.
addToLibrary({
  $SlicksNet: {
    pc: null,
    ctl: null,
    game: null,
    state: 0,         // 0 connecting, 1 open, -1 failed
    queue: [],
    error: '',
    start: function () {
      var N = SlicksNet;
      if (N.pc) return;
      try {
        var pc = new RTCPeerConnection({ iceServers: [] });   // the server has a public address
        N.pc = pc;
        N.ctl = pc.createDataChannel('ctl', { ordered: true });
        N.game = pc.createDataChannel('game', { ordered: false, maxRetransmits: 0 });
        var opened = 0;
        [N.ctl, N.game].forEach(function (ch) {
          ch.binaryType = 'arraybuffer';
          ch.onmessage = function (e) { N.queue.push(new Uint8Array(e.data)); };
          ch.onopen = function () { if (++opened == 2) N.state = 1; };
          ch.onclose = function () { N.state = -1; N.error = 'connection closed'; };
        });
        pc.onconnectionstatechange = function () {
          if (pc.connectionState == 'failed' || pc.connectionState == 'closed') {
            N.state = -1;
            N.error = 'WebRTC ' + pc.connectionState;
          }
        };
        pc.createOffer().then(function (offer) {
          return pc.setLocalDescription(offer);
        }).then(function () {
          // non-trickle: wait until the ICE candidates are in the offer
          return new Promise(function (resolve) {
            if (pc.iceGatheringState == 'complete') return resolve();
            pc.onicegatheringstatechange = function () {
              if (pc.iceGatheringState == 'complete') resolve();
            };
            setTimeout(resolve, 3000);
          });
        }).then(function () {
          return fetch('api/rtc', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ type: pc.localDescription.type, sdp: pc.localDescription.sdp })
          });
        }).then(function (r) {
          if (!r.ok) throw new Error('server answered ' + r.status);
          return r.json();
        }).then(function (answer) {
          return pc.setRemoteDescription(answer);
        }).catch(function (e) {
          N.state = -1;
          N.error = String(e && e.message ? e.message : e);
        });
      } catch (e) {
        N.state = -1;
        N.error = String(e);
      }
    }
  },

  slicks_rtc_start__deps: ['$SlicksNet'],
  slicks_rtc_start: function () { SlicksNet.start(); },

  slicks_rtc_state__deps: ['$SlicksNet'],
  slicks_rtc_state: function () { return SlicksNet.state; },

  slicks_rtc_error__deps: ['$SlicksNet'],
  slicks_rtc_error: function (buf, cap) { stringToUTF8(SlicksNet.error, buf, cap); },

  slicks_rtc_send__deps: ['$SlicksNet'],
  slicks_rtc_send: function (ptr, len, reliable) {
    var N = SlicksNet, ch = reliable ? N.ctl : N.game;
    if (N.state != 1 || !ch || ch.readyState != 'open') return -1;
    try {
      ch.send(HEAPU8.slice(ptr, ptr + len));
    } catch (e) {
      return -1;
    }
    return 0;
  },

  slicks_rtc_recv__deps: ['$SlicksNet'],
  slicks_rtc_recv: function (ptr, cap) {
    var m = SlicksNet.queue.shift();
    if (!m) return 0;
    var n = Math.min(m.length, cap);
    HEAPU8.set(m.subarray(0, n), ptr);
    return n;
  }
});
