package main

import (
	"bufio"
	"context"
	"encoding/json"
	"fmt"
	"math"
	"os"
	"os/exec"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"time"
)

const (
	maxApps    = 12
	maxOutputs = 8
	maxIDBytes = 127 // an output's id on the panel (Output::id)
)

// Streams that are not apps anyone wants a slider for.
var skipApps = map[string]bool{"pavucontrol": true, "pwvucontrol": true, "deskmixer": true, "speech-dispatcher": true}

var (
	percentRe = regexp.MustCompile(`(\d+)%`)
	idRe      = regexp.MustCompile(`[^a-z0-9._+-]+`)
)

// The state the panel draws: the default output (master), every output, and one strip per app.
type Strip struct {
	ID   string `json:"id,omitempty"`
	Name string `json:"name"`
	Vol  int    `json:"vol"`
	Mute bool   `json:"mute"`
	Play *bool  `json:"play,omitempty"`
}

type Output struct {
	ID      string `json:"id"`
	Name    string `json:"name"`
	Default bool   `json:"def"`
}

type State struct {
	T      string   `json:"t"`
	Master Strip    `json:"master"`
	Outs   []Output `json:"outs"`
	Apps   []Strip  `json:"apps"`
}

// A message from the panel: {"t":"vol","id":"app:firefox","vol":40}, {"t":"mute",...,"mute":true}, {"t":"out","id":sink}.
type Message struct {
	T    string   `json:"t"`
	ID   string   `json:"id"`
	Vol  *float64 `json:"vol"`
	Mute *bool    `json:"mute"`
}

// Runner runs pactl with these arguments and returns what it printed. Tests swap it for a fake.
type Runner func(args ...string) (string, error)

func pactl(args ...string) (string, error) {
	ctx, cancel := context.WithTimeout(context.Background(), 3*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, "pactl", args...)
	cmd.Env = append(os.Environ(), "LC_ALL=C")
	var stderr strings.Builder
	cmd.Stderr = &stderr
	out, err := cmd.Output()
	if err != nil {
		return "", fmt.Errorf("pactl %s: %v %s", args[0], err, truncate(strings.TrimSpace(stderr.String()), 120))
	}
	return string(out), nil
}

// Sound is PipeWire as pactl shows it, and the changes the panel asks for.
type Sound struct {
	run     Runner
	streams map[string][]int // app id -> sink-input indexes, from the last State()
}

func NewSound(run Runner) *Sound { return &Sound{run: run, streams: map[string][]int{}} }

type volume map[string]struct {
	ValuePercent string `json:"value_percent"`
}

// level is the average of the channels, in percent.
func (v volume) level() int {
	sum, n := 0, 0
	for _, ch := range v {
		if m := percentRe.FindStringSubmatch(ch.ValuePercent); m != nil {
			p, _ := strconv.Atoi(m[1])
			sum += p
			n++
		}
	}
	if n == 0 {
		return 0
	}
	return int(math.Round(float64(sum) / float64(n)))
}

type sink struct {
	Name        string `json:"name"`
	Description string `json:"description"`
	Mute        bool   `json:"mute"`
	Volume      volume `json:"volume"`
}

type sinkInput struct {
	Index      int            `json:"index"`
	Mute       bool           `json:"mute"`
	Corked     bool           `json:"corked"`
	Volume     volume         `json:"volume"`
	Properties map[string]any `json:"properties"`
}

func prop(props map[string]any, key string) string {
	s, _ := props[key].(string)
	return s
}

// appKey is the app's binary (or name), made safe to go into the panel's JSON as an id.
func appKey(props map[string]any) string {
	name := prop(props, "application.process.binary")
	if name == "" {
		name = prop(props, "application.name")
	}
	return strings.Trim(idRe.ReplaceAllString(strings.ToLower(strings.TrimSpace(name)), "-"), "-")
}

func appTitle(props map[string]any) string {
	for _, key := range []string{"application.name", "application.process.binary"} {
		if s := prop(props, key); s != "" {
			return truncate(s, 24)
		}
	}
	return "?"
}

func truncate(s string, n int) string {
	r := []rune(s)
	if len(r) > n {
		return string(r[:n])
	}
	return s
}

func (s *Sound) list(what string, into any) error {
	out, err := s.run("--format=json", "list", what)
	if err != nil {
		return err
	}
	if strings.TrimSpace(out) == "" {
		out = "[]"
	}
	return json.Unmarshal([]byte(out), into)
}

func (s *Sound) State() (State, error) {
	def, err := s.run("get-default-sink")
	if err != nil {
		return State{}, err
	}
	def = strings.TrimSpace(def)
	var sinks []sink
	if err := s.list("sinks", &sinks); err != nil {
		return State{}, err
	}
	state := State{T: "state", Master: Strip{Name: "No output"}, Outs: []Output{}, Apps: []Strip{}}
	for _, k := range sinks {
		if len(k.Name) > maxIDBytes { // the panel could not name it back
			continue
		}
		name := k.Description
		if name == "" {
			name = k.Name
		}
		name = truncate(name, 40)
		if k.Name == def {
			state.Master = Strip{Name: name, Vol: k.Volume.level(), Mute: k.Mute}
		}
		state.Outs = append(state.Outs, Output{ID: k.Name, Name: name, Default: k.Name == def})
	}
	sort.SliceStable(state.Outs, func(i, j int) bool {
		return strings.ToLower(state.Outs[i].Name) < strings.ToLower(state.Outs[j].Name)
	})
	if len(state.Outs) > maxOutputs {
		state.Outs = state.Outs[:maxOutputs]
	}

	var inputs []sinkInput
	if err := s.list("sink-inputs", &inputs); err != nil {
		return State{}, err
	}
	apps := map[string]*Strip{}
	var order []string
	streams := map[string][]int{}
	for _, in := range inputs {
		key := appKey(in.Properties)
		if key == "" || skipApps[key] || prop(in.Properties, "media.role") == "event" {
			continue
		}
		id := "app:" + truncate(key, 32)
		streams[id] = append(streams[id], in.Index)
		level, playing := in.Volume.level(), !in.Corked
		if app, ok := apps[id]; ok { // one slider per app: the loudest stream, muted only when all are
			app.Vol = max(app.Vol, level)
			app.Mute = app.Mute && in.Mute
			*app.Play = *app.Play || playing
		} else {
			apps[id] = &Strip{ID: id, Name: appTitle(in.Properties), Vol: level, Mute: in.Mute, Play: &playing}
			order = append(order, id)
		}
	}
	s.streams = streams
	for _, id := range order {
		state.Apps = append(state.Apps, *apps[id])
	}
	sort.SliceStable(state.Apps, func(i, j int) bool {
		return strings.ToLower(state.Apps[i].Name) < strings.ToLower(state.Apps[j].Name)
	})
	if len(state.Apps) > maxApps {
		state.Apps = state.Apps[:maxApps]
	}
	return state, nil
}

func (s *Sound) SetVolume(target string, vol float64) error {
	v := fmt.Sprintf("%d%%", int(math.Max(0, math.Min(100, vol))))
	if target == "master" {
		_, err := s.run("set-sink-volume", "@DEFAULT_SINK@", v)
		return err
	}
	for _, index := range s.streams[target] {
		if _, err := s.run("set-sink-input-volume", strconv.Itoa(index), v); err != nil {
			return err
		}
	}
	return nil
}

func (s *Sound) SetMute(target string, mute bool) error {
	flag := "0"
	if mute {
		flag = "1"
	}
	if target == "master" {
		_, err := s.run("set-sink-mute", "@DEFAULT_SINK@", flag)
		return err
	}
	for _, index := range s.streams[target] {
		if _, err := s.run("set-sink-input-mute", strconv.Itoa(index), flag); err != nil {
			return err
		}
	}
	return nil
}

// SetOutput makes the sink the default and moves every app to it: an app pinned to an output does not follow the
// default by itself.
func (s *Sound) SetOutput(sink string) error {
	if _, err := s.run("set-default-sink", sink); err != nil {
		return err
	}
	var indexes []int
	for _, list := range s.streams {
		indexes = append(indexes, list...)
	}
	sort.Ints(indexes)
	for _, index := range indexes {
		s.run("move-sink-input", strconv.Itoa(index), sink) // a stream that just ended cannot move: fine
	}
	return nil
}

// Apply carries out a message from the panel; anything it does not know is ignored.
func (s *Sound) Apply(m Message) error {
	switch {
	case m.T == "vol" && m.Vol != nil:
		return s.SetVolume(m.ID, *m.Vol)
	case m.T == "mute" && m.Mute != nil:
		return s.SetMute(m.ID, *m.Mute)
	case m.T == "out" && m.ID != "":
		return s.SetOutput(m.ID)
	}
	return nil
}

// Watch signals `changed` whenever PipeWire reports a sink, stream or default change, and after the sound server
// restarted. It runs until the program ends.
func Watch(changed chan<- struct{}) {
	poke := func() {
		select {
		case changed <- struct{}{}:
		default:
		}
	}
	for {
		cmd := exec.Command("pactl", "subscribe")
		cmd.Env = append(os.Environ(), "LC_ALL=C")
		out, err := cmd.StdoutPipe()
		if err == nil {
			err = cmd.Start()
		}
		if err != nil {
			fmt.Fprintln(os.Stderr, "pactl subscribe:", err)
		} else {
			lines := bufio.NewScanner(out)
			for lines.Scan() {
				line := lines.Text()
				if strings.Contains(line, "'remove'") || strings.Contains(line, " sink ") ||
					strings.Contains(line, " sink-input ") || strings.Contains(line, " server ") {
					poke()
				}
			}
			cmd.Process.Kill()
			cmd.Wait()
		}
		poke() // the sound server restarted: read everything again
		time.Sleep(2 * time.Second)
	}
}
