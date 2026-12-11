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

// The whole link through a pty: hello and state out, a slider move in, pactl called.
func TestRunLink(t *testing.T) {
	master, path := openPty(t)
	panel, err := OpenPanel(path)
	if err != nil {
		t.Fatal(err)
	}
	fake := &fakePactl{}
	errs := make(chan error, 1)
	go func() { errs <- RunLink(panel, NewSound(fake.run), make(chan struct{}), false) }()

	lines := bufio.NewScanner(master)
	next := func() map[string]any {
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
	deadline := time.Now().Add(3 * time.Second)
	for time.Now().Before(deadline) {
		for _, c := range fakeCalls(fake) {
			if c == "set-sink-volume @DEFAULT_SINK@ 25%" {
				panel.Close()
				<-errs
				return
			}
		}
		time.Sleep(20 * time.Millisecond)
	}
	t.Errorf("volume not set; calls %v", fakeCalls(fake))
	panel.Close()
	<-errs
}
