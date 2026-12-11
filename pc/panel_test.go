package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"os"
	"strings"
	"testing"
	"time"

	"golang.org/x/sys/unix"
)

func TestReadMessagesSkipsLogsAndLongLines(t *testing.T) {
	in := "I (123) boot: hi\n" + strings.Repeat("x", 20000) + "\n{\"t\":\"vol\",\"id\":\"master\",\"vol\":5}\n{bad\n" +
		"{\"t\":\"vol\",\"id\":\"app:x\",\"vol\":\"loud\"}\n{\"t\":\"mute\",\"id\":\"master\",\"mute\":true}\n"
	out := make(chan Message, 8)
	ReadMessages(strings.NewReader(in), out, nil)
	close(out)
	var got []string
	for m := range out {
		got = append(got, m.T+" "+m.ID)
	}
	if strings.Join(got, ",") != "vol master,mute master" {
		t.Errorf("got %v", got)
	}
}

// openPty returns the controlling side of a new pseudo terminal and the path of the other side.
func openPty(t *testing.T) (*os.File, string) {
	master, err := os.OpenFile("/dev/ptmx", os.O_RDWR, 0)
	if err != nil {
		t.Skip("no pty:", err)
	}
	fd := int(master.Fd())
	if err := unix.IoctlSetPointerInt(fd, unix.TIOCSPTLCK, 0); err != nil {
		t.Fatal(err)
	}
	n, err := unix.IoctlGetInt(fd, unix.TIOCGPTN)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { master.Close() })
	return master, fmt.Sprintf("/dev/pts/%d", n)
}

// The whole link through a pty: hello and state out, a slider move in and pactl called, a change that changed nothing
// not sent, and a panel that restarted (its hello) gets the state again.
func TestRunLink(t *testing.T) {
	master, path := openPty(t)
	panel, err := OpenPanel(path)
	if err != nil {
		t.Fatal(err)
	}
	fake := &fakePactl{}
	changed := make(chan struct{}, 1)
	errs := make(chan error, 1)
	go func() { errs <- RunLink(panel, NewSound(fake.run), changed, false) }()
	defer func() {
		panel.Close()
		<-errs
	}()

	lines := bufio.NewScanner(master)
	next := func() map[string]any {
		t.Helper()
		master.SetReadDeadline(time.Now().Add(3 * time.Second))
		if !lines.Scan() {
			t.Fatal("no line from the PC:", lines.Err())
		}
		var m map[string]any
		if err := json.Unmarshal(lines.Bytes(), &m); err != nil {
			t.Fatalf("%q: %v", lines.Text(), err)
		}
		return m
	}
	if m := next(); m["t"] != "hello" {
		t.Fatalf("first line %v", m)
	}
	if m := next(); m["t"] != "state" || len(m["apps"].([]any)) != 2 {
		t.Fatalf("state %v", m)
	}

	master.Write([]byte("I (5) log line\n{\"t\":\"vol\",\"id\":\"master\",\"vol\":25}\n"))
	waitFor(t, fake, "set-sink-volume @DEFAULT_SINK@ 25%")

	changed <- struct{}{} // the same state again: nothing to send
	master.Write([]byte("{\"t\":\"hello\",\"proto\":1}\n"))
	if m := next(); m["t"] != "state" {
		t.Fatalf("after the panel's hello: %v", m)
	}
}

func waitFor(t *testing.T, fake *fakePactl, call string) {
	t.Helper()
	for deadline := time.Now().Add(3 * time.Second); time.Now().Before(deadline); time.Sleep(10 * time.Millisecond) {
		for _, c := range fakeCalls(fake) {
			if c == call {
				return
			}
		}
	}
	t.Fatalf("no %q; calls %v", call, fakeCalls(fake))
}
