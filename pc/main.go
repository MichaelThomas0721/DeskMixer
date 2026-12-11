// Desk Mixer V1 PC program: links the touchscreen to PipeWire.
//
// It reads the sound state through pactl (PipeWire's PulseAudio server), sends it to the panel over USB serial as one
// JSON line, and carries out what the panel sends back: master volume and mute, per-app volume and mute, and the
// output. Run `deskmixer --print` to see the state without a panel. The protocol is in notes/v1-protocol.md.
package main

import (
	"bytes"
	"encoding/json"
	"flag"
	"fmt"
	"log"
	"os"
	"time"
)

const protocol = 1

func main() {
	port := flag.String("port", "", "serial port of the panel (default: the first Espressif device)")
	printOnly := flag.Bool("print", false, "print the sound state once and exit")
	verbose := flag.Bool("v", false, "log messages from the panel")
	flag.Parse()
	log.SetFlags(0)

	sound := NewSound(pactl)
	if *printOnly {
		state, err := sound.State()
		if err != nil {
			log.Fatal(err)
		}
		out, _ := json.MarshalIndent(state, "", "  ")
		fmt.Println(string(out))
		return
	}

	changed := make(chan struct{}, 1)
	go Watch(changed)
	for {
		path := *port
		if path == "" {
			path = FindPort()
		}
		if _, err := os.Stat(path); path == "" || err != nil {
			time.Sleep(2 * time.Second)
			continue
		}
		panel, err := OpenPanel(path)
		if err != nil {
			log.Printf("cannot open %s: %v", path, err)
			time.Sleep(3 * time.Second)
			continue
		}
		log.Println("panel on", path)
		err = RunLink(panel, sound, changed, *verbose)
		panel.Close()
		log.Println("panel link lost:", err)
		time.Sleep(time.Second)
	}
}

// RunLink serves one panel until its link fails: the state whenever PipeWire says something changed, a ping every 2 s
// otherwise (the panel shows "No PC" after 5 s of silence), and what the panel asks for.
func RunLink(panel *Panel, sound *Sound, changed <-chan struct{}, verbose bool) error {
	msgs := make(chan Message, 64)
	readErr := make(chan error, 1)
	done := make(chan struct{})
	defer close(done)
	go func() { readErr <- ReadMessages(panel.f, msgs, done) }()

	if err := panel.Send(map[string]any{"t": "hello", "proto": protocol}); err != nil {
		return err
	}
	var lastSent []byte
	lastPing := time.Now()
	sendState := func() error {
		state, err := sound.State()
		if err != nil {
			log.Println("reading sound:", err)
			return nil
		}
		data, _ := json.Marshal(state)
		if bytes.Equal(data, lastSent) {
			return nil
		}
		lastSent, lastPing = data, time.Now()
		return panel.SendRaw(data)
	}
	// What PipeWire reports comes in bursts (a volume is a change on the stream and on its sink): one read 30 ms after
	// the first of them.
	var soon <-chan time.Time
	later := func() {
		if soon == nil {
			soon = time.After(30 * time.Millisecond)
		}
	}
	if err := sendState(); err != nil {
		return err
	}
	ticker := time.NewTicker(500 * time.Millisecond)
	defer ticker.Stop()
	for {
		select {
		case err := <-readErr:
			return err
		case <-changed:
			later()
		case <-soon:
			soon = nil
			if err := sendState(); err != nil {
				return err
			}
		case <-ticker.C:
			if time.Since(lastPing) > 2*time.Second {
				if err := panel.Send(map[string]string{"t": "ping"}); err != nil {
					return err
				}
				lastPing = time.Now()
			}
		case m := <-msgs:
			// A drag sends many values: only the newest per target matters. What they change comes back as an event.
			batch := []Message{m}
		drain:
			for {
				select {
				case m := <-msgs:
					batch = append(batch, m)
				default:
					break drain
				}
			}
			for _, m := range Latest(batch) {
				if verbose {
					log.Printf("< %+v", m)
				}
				if m.T == "hello" {
					lastSent = nil // the panel restarted: send the whole state again
					later()
				} else if err := sound.Apply(m); err != nil {
					log.Println(err)
				}
			}
		}
	}
}

// Latest keeps the newest message per kind and target, in the order they first came.
func Latest(batch []Message) []Message {
	index := map[[2]string]int{}
	var out []Message
	for _, m := range batch {
		key := [2]string{m.T, m.ID}
		if i, ok := index[key]; ok {
			out[i] = m
		} else {
			index[key] = len(out)
			out = append(out, m)
		}
	}
	return out
}
