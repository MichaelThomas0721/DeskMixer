package main

import (
	"bufio"
	"bytes"
	"encoding/json"
	"io"
	"os"
	"path/filepath"
	"sort"
	"time"

	"golang.org/x/sys/unix"
)

// FindPort is the panel's USB serial port: the first Espressif device.
func FindPort() string {
	var found []string
	for _, pattern := range []string{"/dev/serial/by-id/*Espressif*", "/dev/serial/by-id/*JTAG*"} {
		matches, _ := filepath.Glob(pattern)
		found = append(found, matches...)
	}
	if len(found) == 0 {
		return ""
	}
	sort.Strings(found)
	return found[0]
}

// Panel is the USB Serial/JTAG link to the screen: one JSON object per line each way.
type Panel struct {
	f *os.File
}

func OpenPanel(path string) (*Panel, error) {
	fd, err := unix.Open(path, unix.O_RDWR|unix.O_NOCTTY|unix.O_NONBLOCK|unix.O_CLOEXEC, 0)
	if err != nil {
		return nil, err
	}
	t, err := unix.IoctlGetTermios(fd, unix.TCGETS)
	if err != nil {
		unix.Close(fd)
		return nil, err
	}
	// Raw bytes both ways (cfmakeraw), and closing must not drop the lines that can restart the chip (HUPCL).
	t.Iflag &^= unix.IGNBRK | unix.BRKINT | unix.PARMRK | unix.ISTRIP | unix.INLCR | unix.IGNCR | unix.ICRNL | unix.IXON
	t.Oflag &^= unix.OPOST
	t.Lflag &^= unix.ECHO | unix.ECHONL | unix.ICANON | unix.ISIG | unix.IEXTEN
	t.Cflag &^= unix.CSIZE | unix.PARENB | unix.HUPCL
	t.Cflag |= unix.CS8 | unix.CREAD | unix.CLOCAL
	t.Cc[unix.VMIN], t.Cc[unix.VTIME] = 1, 0
	if err := unix.IoctlSetTermios(fd, unix.TCSETS, t); err != nil {
		unix.Close(fd)
		return nil, err
	}
	// A non-blocking descriptor goes to Go's poller: reads wait without a thread, and deadlines work.
	return &Panel{f: os.NewFile(uintptr(fd), path)}, nil
}

func (p *Panel) Send(msg any) error {
	data, err := json.Marshal(msg)
	if err != nil {
		return err
	}
	return p.SendRaw(data)
}

// SendRaw sends one JSON object that is already encoded. A panel that stops reading for 2 s counts as gone.
func (p *Panel) SendRaw(data []byte) error {
	p.f.SetWriteDeadline(time.Now().Add(2 * time.Second))
	_, err := p.f.Write(append(data, '\n'))
	return err
}

func (p *Panel) Close() error { return p.f.Close() }

// ReadMessages passes every JSON line from r to out until r fails or done closes. Log lines of the firmware, which
// share the port, and lines too long to be a message are skipped.
func ReadMessages(r io.Reader, out chan<- Message, done <-chan struct{}) error {
	br := bufio.NewReaderSize(r, 16384)
	skipping := false
	for {
		line, err := br.ReadSlice('\n')
		if err == bufio.ErrBufferFull {
			skipping = true
			continue
		}
		if err != nil {
			return err
		}
		if skipping {
			skipping = false
			continue
		}
		text := bytes.TrimSpace(line)
		if len(text) == 0 || text[0] != '{' {
			continue
		}
		var m Message
		if json.Unmarshal(text, &m) != nil {
			continue
		}
		select {
		case out <- m:
		case <-done:
			return nil
		}
	}
}
