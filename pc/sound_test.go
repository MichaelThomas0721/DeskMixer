package main

import (
	"encoding/json"
	"fmt"
	"reflect"
	"slices"
	"strings"
	"sync"
	"testing"
)

func vol(percents ...int) map[string]any {
	v := map[string]any{}
	for i, p := range percents {
		v[fmt.Sprint("ch", i)] = map[string]string{"value_percent": fmt.Sprint(p, "%")}
	}
	return v
}

var sinks = []any{
	map[string]any{"name": "alsa_output.usb-dac", "description": "USB DAC", "mute": false, "volume": vol(40, 40)},
	map[string]any{"name": "alsa_output.hdmi", "description": "HDMI / Receiver", "mute": true, "volume": vol(70, 70)},
}

var inputs = []any{
	map[string]any{"index": 11, "mute": false, "corked": false, "volume": vol(80, 60),
		"properties": map[string]string{"application.name": "Firefox", "application.process.binary": "firefox"}},
	map[string]any{"index": 12, "mute": true, "corked": true, "volume": vol(30, 30),
		"properties": map[string]string{"application.name": "Firefox", "application.process.binary": "firefox"}},
	map[string]any{"index": 13, "mute": true, "corked": false, "volume": vol(50, 50),
		"properties": map[string]string{"application.name": "Spotify", "application.process.binary": "spotify"}},
	map[string]any{"index": 14, "mute": false, "corked": false, "volume": vol(100),
		"properties": map[string]string{"application.name": "bell", "media.role": "event", "application.process.binary": "gnome-shell"}},
}

// fakePactl answers like pactl on a PC with a USB DAC and an HDMI receiver, and records every call.
type fakePactl struct {
	mu    sync.Mutex
	calls [][]string
}

func (f *fakePactl) run(args ...string) (string, error) {
	f.mu.Lock()
	f.calls = append(f.calls, args)
	f.mu.Unlock()
	switch {
	case slices.Equal(args, []string{"get-default-sink"}):
		return "alsa_output.usb-dac\n", nil
	case len(args) == 3 && args[1] == "list":
		list := inputs
		if args[2] == "sinks" {
			list = sinks
		}
		out, _ := json.Marshal(list)
		return string(out), nil
	}
	return "", nil
}

func newTestSound(t *testing.T) (*Sound, *fakePactl, State) {
	fake := &fakePactl{}
	sound := NewSound(fake.run)
	state, err := sound.State()
	if err != nil {
		t.Fatal(err)
	}
	fake.calls = nil
	return sound, fake, state
}

func ptr[T any](v T) *T { return &v }

func TestMasterIsDefaultSink(t *testing.T) {
	_, _, state := newTestSound(t)
	if want := (Strip{Name: "USB DAC", Vol: 40}); !reflect.DeepEqual(state.Master, want) {
		t.Errorf("master = %+v, want %+v", state.Master, want)
	}
	if len(state.Outs) != 2 || state.Outs[0].Name != "HDMI / Receiver" || state.Outs[0].Default || !state.Outs[1].Default {
		t.Errorf("outs = %+v", state.Outs)
	}
}

func TestAppsGroupedAndEventsSkipped(t *testing.T) {
	_, _, state := newTestSound(t)
	want := []Strip{
		{ID: "app:firefox", Name: "Firefox", Vol: 70, Mute: false, Play: ptr(true)},
		{ID: "app:spotify", Name: "Spotify", Vol: 50, Mute: true, Play: ptr(true)},
	}
	if !reflect.DeepEqual(state.Apps, want) {
		got, _ := json.Marshal(state.Apps)
		t.Errorf("apps = %s", got)
	}
}

func TestAppVolumeSetsEveryStream(t *testing.T) {
	sound, fake, _ := newTestSound(t)
	sound.Apply(Message{T: "vol", ID: "app:firefox", Vol: ptr(150.0)})
	want := [][]string{{"set-sink-input-volume", "11", "100%"}, {"set-sink-input-volume", "12", "100%"}}
	if !reflect.DeepEqual(fake.calls, want) {
		t.Errorf("calls = %v", fake.calls)
	}
}

func TestMasterMuteAndOutput(t *testing.T) {
	sound, fake, _ := newTestSound(t)
	sound.Apply(Message{T: "mute", ID: "master", Mute: ptr(true)})
	sound.Apply(Message{T: "out", ID: "alsa_output.hdmi"})
	want := [][]string{
		{"set-sink-mute", "@DEFAULT_SINK@", "1"},
		{"set-default-sink", "alsa_output.hdmi"},
		{"move-sink-input", "11", "alsa_output.hdmi"},
		{"move-sink-input", "12", "alsa_output.hdmi"},
		{"move-sink-input", "13", "alsa_output.hdmi"},
	}
	if !reflect.DeepEqual(fake.calls, want) {
		t.Errorf("calls = %v", fake.calls)
	}
}

func TestUnknownMessageIgnored(t *testing.T) {
	sound, fake, _ := newTestSound(t)
	sound.Apply(Message{T: "vol", ID: "app:firefox"})
	sound.Apply(Message{T: "reboot"})
	if len(fake.calls) != 0 {
		t.Errorf("calls = %v", fake.calls)
	}
}

func TestLatestKeepsNewestPerTarget(t *testing.T) {
	got := Latest([]Message{
		{T: "vol", ID: "master", Vol: ptr(10.0)},
		{T: "vol", ID: "app:x", Vol: ptr(5.0)},
		{T: "vol", ID: "master", Vol: ptr(30.0)},
		{T: "mute", ID: "master", Mute: ptr(true)},
	})
	if len(got) != 3 || *got[0].Vol != 30 || got[1].ID != "app:x" || got[2].T != "mute" {
		t.Errorf("latest = %+v", got)
	}
}

// fakeCalls is every call so far, one string each.
func fakeCalls(f *fakePactl) []string {
	f.mu.Lock()
	defer f.mu.Unlock()
	var out []string
	for _, c := range f.calls {
		out = append(out, strings.Join(c, " "))
	}
	return out
}
