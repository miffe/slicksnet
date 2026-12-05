// Package proto implements the wire format of the Slicks 'N' Slide network protocol version 1
// (see src/sdlnet/notes/protocol.md): packet header, all message bodies and the reliable channel.
package proto

import (
	"encoding/binary"
	"errors"
	"strconv"
	"strings"
)

// Header constants.
const (
	Magic   = 0x53
	Version = 1
	// GameVersion is HELLO's protocol field: the game version that can play together
	// (2 = track CRCs without the TOP 10 part). Old games get a refusal instead of odd errors.
	GameVersion = 2
	HdrLen      = 4
	MaxPkt      = 1400
)

// Datagram types.
const (
	TDiscover  = 0x01
	TAnnounce  = 0x02
	TPing      = 0x03
	TPong      = 0x04
	TInput     = 0x10
	TFrames    = 0x11
	THash      = 0x12
	TRel       = 0x20
	TAck       = 0x21
	TPunch     = 0x30
	TList      = 0x40
	TListed    = 0x41
	TRegister  = 0x42
	TCreate    = 0x43
	TCreated   = 0x44
	TConnect   = 0x45
	TIntroduce = 0x46
	TRelay     = 0x47
)

// Reliable message types (inside REL).
const (
	MHello    = 0x01
	MWelcome  = 0x02
	MRefuse   = 0x03
	MLobby    = 0x04
	MLeave    = 0x05
	MPeerLeft = 0x06
	MMatch    = 0x10
	MShopDone = 0x11
	MRaceSet  = 0x12
	MReady    = 0x13
	MGo       = 0x14
	MEvent    = 0x15
	MRaceDone = 0x16
	MNext     = 0x17
	MDesync   = 0x18
	MChat     = 0x19
)

// Sizes of fixed records.
const (
	PlayerLen   = 30
	SlotInfoLen = 33
	SlotDefLen  = 31
	SettingsLen = 22
	FrameLen    = 7
	GameInfoLen = 38 // the field list sums to 38 (protocol.md says 36)
	NameLen     = 24
)

// Slot types.
const (
	SlotEmpty    = 0
	SlotComputer = 1
	SlotHuman    = 0xFF
)

// Frame event bits.
const (
	EvEndRace  = 1
	EvEndMatch = 2
)

// ErrShort is returned when a packet is truncated or malformed.
var ErrShort = errors.New("proto: short or malformed packet")

// Packet is a decoded datagram: header fields plus the body after the header.
type Packet struct {
	Type    byte
	Session byte
	Body    []byte
}

// Parse decodes the 4-byte header.
func Parse(b []byte) (Packet, error) {
	if len(b) < HdrLen || b[0] != Magic || b[1] != Version {
		return Packet{}, ErrShort
	}
	return Packet{Type: b[2], Session: b[3], Body: b[HdrLen:]}, nil
}

// Marshal builds the datagram.
func (p Packet) Marshal() []byte {
	out := make([]byte, 0, HdrLen+len(p.Body))
	out = append(out, Magic, Version, p.Type, p.Session)
	return append(out, p.Body...)
}

// Build is shorthand for Packet{...}.Marshal().
func Build(typ, session byte, body []byte) []byte {
	return Packet{Type: typ, Session: session, Body: body}.Marshal()
}

// w is an append-only little-endian writer.
type w struct{ b []byte }

func (x *w) u8(v byte)    { x.b = append(x.b, v) }
func (x *w) u16(v uint16) { x.b = binary.LittleEndian.AppendUint16(x.b, v) }
func (x *w) u32(v uint32) { x.b = binary.LittleEndian.AppendUint32(x.b, v) }
func (x *w) raw(v []byte) { x.b = append(x.b, v...) }

// str writes s as a fixed-size NUL padded array of n bytes.
func (x *w) str(s string, n int) {
	buf := make([]byte, n)
	copy(buf, s)
	x.b = append(x.b, buf...)
}

// r is a little-endian reader with sticky error.
type r struct {
	b   []byte
	err bool
}

func (x *r) take(n int) []byte {
	if x.err || len(x.b) < n {
		x.err = true
		return make([]byte, n)
	}
	v := x.b[:n]
	x.b = x.b[n:]
	return v
}
func (x *r) u8() byte    { return x.take(1)[0] }
func (x *r) u16() uint16 { return binary.LittleEndian.Uint16(x.take(2)) }
func (x *r) u32() uint32 { return binary.LittleEndian.Uint32(x.take(4)) }
func (x *r) i16() int16  { return int16(x.u16()) }
func (x *r) str(n int) string {
	return CString(x.take(n))
}
func (x *r) done() error {
	if x.err {
		return ErrShort
	}
	return nil
}

// CString converts a NUL padded byte array to a Go string.
func CString(b []byte) string {
	if i := strings.IndexByte(string(b), 0); i >= 0 {
		b = b[:i]
	}
	return string(b)
}

// Itoa formats an unsigned number in decimal.
func Itoa(v uint32) string { return strconv.FormatUint(uint64(v), 10) }
