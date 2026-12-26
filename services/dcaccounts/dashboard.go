package main

import (
	"fmt"
	"io"
	"os"
	"slices"
	"strings"
	"time"
	"unicode/utf8"
)

// Terminal state belongs only to the monitor process, never to the simulation.
// Each refresh is a single write containing just the rows that changed.
type dashboard struct {
	out                            io.Writer
	restore                        func()
	color, host, once, interactive bool
	previous                       []string
	width, height                  int
}

func newDashboard(out io.Writer, interactive, host bool) *dashboard {
	return &dashboard{out: out, host: host, interactive: interactive && out == os.Stdout && os.Getenv("TERM") != "dumb"}
}

func (d *dashboard) open() {
	if d.interactive {
		d.interactive = false
		d.restore = terminalStart()
		if d.restore != nil {
			d.color = os.Getenv("NO_COLOR") == ""
			fmt.Fprint(d.out, "\x1b[?1049h\x1b[?25l")
		}
	}
}
func (d *dashboard) close() {
	if d.restore != nil {
		fmt.Fprint(d.out, "\x1b[0m\x1b[?25h\x1b[?1049l")
		d.restore()
	}
}
func (d *dashboard) draw(h runtimeHistory, now time.Time) error {
	d.open()
	w, rows := 88, 30
	live := d.restore != nil
	if live {
		w, rows = terminalSize()
		if w < 2 || rows < 1 {
			return nil
		}
		w = min(112, w-1)
	}
	var b strings.Builder
	if live && (d.width != w || d.height != rows) {
		b.WriteString("\x1b[2J")
		d.previous = nil
	}
	d.width, d.height = w, rows
	lines := d.render(h, now)
	if !live {
		if slices.Equal(d.previous, lines) {
			return nil
		}
		b.WriteString(strings.Join(lines, "\n") + "\n\n")
	} else {
		for i := 0; i < max(len(lines), len(d.previous)); i++ {
			line := ""
			if i < len(lines) {
				line = lines[i]
			}
			if i < len(d.previous) && d.previous[i] == line {
				continue
			}
			fmt.Fprintf(&b, "\x1b[%d;1H\x1b[2K%s", i+1, line)
		}
	}
	d.previous = lines
	if b.Len() == 0 {
		return nil
	}
	_, err := io.WriteString(d.out, b.String())
	return err
}

const (
	slate    = "38;5;109"
	ice      = "1;38;5;159"
	mint     = "1;38;5;121"
	lavender = "1;38;5;183"
	amber    = "1;38;5;215"
	coral    = "1;38;5;210"
)

func (d *dashboard) tint(color, text string) string {
	if !d.color || color == "" {
		return text
	}
	return "\x1b[" + color + "m" + text + "\x1b[0m"
}
func fitCell(s string, w int) string {
	if w <= 0 {
		return ""
	}
	n := utf8.RuneCountInString(s)
	if n > w {
		return string([]rune(s)[:w-1]) + "…"
	}
	return s + strings.Repeat(" ", w-n)
}
func millis(us uint64) string { return fmt.Sprintf("%.3f ms", float64(us)/1000) }
func tickClock(ticks uint64) string {
	sec := ticks / 120
	return fmt.Sprintf("%02d:%02d:%02d", sec/3600, sec/60%60, sec%60)
}
func trend(samples []runtimeSample, w int) string {
	if len(samples) > w {
		samples = samples[len(samples)-w:]
	}
	var peak uint64
	for _, v := range samples {
		peak = max(peak, v.P99)
	}
	const blocks = "▁▂▃▄▅▆▇█"
	var b strings.Builder
	for _, v := range samples {
		i := int(7 * float64(v.P99) / float64(max(1, peak)))
		b.WriteRune([]rune(blocks)[i])
	}
	return fitCell(b.String(), w) + "  max " + millis(peak)
}

func (h runtimeHistory) status(now time.Time) (string, string) {
	v := h.last
	switch v.Event {
	case "":
		return "WAITING", amber
	case "stopped":
		return "STOPPED", slate
	case "failed":
		return "FAILED", coral
	}
	limit := 4 * time.Second
	if h.sparse {
		limit = 90 * time.Second
	}
	if now.Sub(v.Time) > limit {
		return "STALE", amber
	}
	if v.Event == "started" {
		return "STARTING", ice
	}
	if v.P99 >= 8334 {
		return "OVER BUDGET", coral
	}
	if v.Dropped != 0 {
		return "DROPS", amber
	}
	return "LIVE", mint
}

func (d *dashboard) render(h runtimeHistory, now time.Time) []string {
	w := d.width
	v := h.last
	status, color := h.status(now)
	var lines []string
	put := func(style, text string) {
		if len(lines) < d.height {
			lines = append(lines, d.tint(style, strings.TrimRight(fitCell(text, w), " ")))
		}
	}
	title := "  ◆  " + strings.ToUpper(gameTitle) + "    /    SERVER"
	if w < 64 {
		title = " DC  /  SERVER"
		if !persistentCharacters {
			title = " " + gameTitle + " / SERVER"
		}
	}
	if w >= 72 && v.Event != "legacy" {
		title += "   " + gameVersion
	}
	put(color, fitCell(title, w-len(status)-5)+"●  "+status)
	footer := "Ctrl+C  Close monitor"
	if d.host {
		footer = "Ctrl+C  Stop server"
	} else if d.once {
		footer = "Snapshot"
	}
	if v.Event == "" {
		put(slate, "  Waiting for the first complete heartbeat.")
		put(slate, "  "+footer)
		return lines
	}
	clock := v.Time.UTC().Format("15:04:05 UTC")
	if w < 65 || d.height < 15 {
		put(ice, fmt.Sprintf(" %d/%d online   %s", v.Online, monitorCapacity(), clock))
		put("", fmt.Sprintf(" p99 %s   p95 %s", millis(v.P99), millis(v.P95)))
		put("", fmt.Sprintf(" Tick %d   Queue max %d", v.Ticks, v.Queue))
		if persistentCharacters && v.Event != "legacy" {
			put(lavender, fmt.Sprintf(" Brook %d   Cave %d   Hart %d", v.Brook, v.Cave, v.Phase))
			put("", fmt.Sprintf(" Saves %d   Drops %d", v.Saves, v.Dropped))
		}
		put(slate, " "+footer)
		return lines
	}
	slots := strings.Repeat("●", v.Online) + strings.Repeat("○", monitorCapacity()-v.Online)
	put("", fmt.Sprintf("  %s %d / %d online    Sim %s    %s", slots, v.Online, monitorCapacity(), tickClock(v.Ticks), clock))
	// A split table keeps the action and its cost visible on the same row.
	left := (w - 3) / 2
	right := w - 3 - left
	border := func(a, b, c string) { put(slate, a+strings.Repeat("─", left)+b+strings.Repeat("─", right)+c) }
	cell := func(name, value string, size int) string {
		return fitCell("  "+name, size-utf8.RuneCountInString(value)-2) + value + "  "
	}
	row := func(style, a, b, c, e string) {
		if len(lines) >= d.height {
			return
		}
		x, y := cell(a, b, left), cell(c, e, right)
		bar := d.tint(slate, "│")
		lines = append(lines, bar+d.tint(style, fitCell(x, left))+bar+d.tint(style, fitCell(y, right))+bar)
	}
	border("╭", "┬", "╮")
	if !persistentCharacters {
		row(ice, "World", "Cinder Harbor", "Simulation", "60 Hz")
		border("├", "┼", "┤")
		row("", "Tick p95", millis(v.P95), "Players", fmt.Sprintf("%d / 5", v.Online))
		row("", "Tick p99", millis(v.P99), "Host ticks", fmt.Sprint(v.Ticks))
		row("", "Host clock", "120 Hz", "Output drops", fmt.Sprint(v.Dropped))
	} else if v.Event == "legacy" {
		row(ice, "Simulation", "120 Hz", "Heartbeat", "60 s")
		border("├", "┼", "┤")
		row("", "Tick p95", millis(v.P95), "Players", fmt.Sprintf("%d / 5", v.Online))
		row("", "Tick p99", millis(v.P99), "Ticks", fmt.Sprint(v.Ticks))
		row("", "Tick budget", "8.333 ms", "Queue max", fmt.Sprintf("%d ticks", v.Queue))
	} else {
		hart := []string{"Waiting", "Phase 1", "Phase 2", "Phase 3", "Defeated"}[v.Phase]
		if v.Complete == 1 {
			hart = "Defeated"
		}
		row(ice, "Simulation", "120 Hz", "Knockwater", fmt.Sprintf("Hunt %d", v.Hunt))
		border("├", "┼", "┤")
		row("", "Tick p95", millis(v.P95), "Birch Brook", fmt.Sprint(v.Brook))
		row("", "Tick p99", millis(v.P99), "In cave", fmt.Sprint(v.Cave))
		row("", "Tick budget", "8.333 ms", "Hollow Hart", hart)
		row("", "Queue max", fmt.Sprintf("%d ticks", v.Queue), "Attempt", fmt.Sprint(v.Attempt))
		border("├", "┼", "┤")
		row(ice, "Commands", "Session", "Operations", "Session")
		if !h.sparse {
			row("", "Admitted", fmt.Sprint(v.Admitted), "Committed", fmt.Sprint(v.Committed))
			row("", "Confirm p99", millis(v.Confirm), "Replayed", fmt.Sprint(v.Replayed))
		}
		row("", "Rejected", fmt.Sprint(v.Rejected), "Profile saves", fmt.Sprint(v.Saves))
		row("", "Ticks", fmt.Sprint(v.Ticks), "Output drops", fmt.Sprint(v.Dropped))
	}
	border("╰", "┴", "╯")
	if persistentCharacters && v.Event != "legacy" {
		labels := []string{"Log", "Bridge", "Jaw", "Roots", "Portal"}
		for i, label := range labels {
			mark := "○"
			if v.Openings&(1<<i) != 0 {
				mark = "●"
			}
			labels[i] = mark + " " + label
		}
		put(lavender, "  Route    "+strings.Join(labels, "   "))
	}
	if len(h.samples) > 0 {
		put(ice, "  p99      "+trend(h.samples, min(historyLength, w-35)))
	}
	if v.Event == "legacy" {
		put(slate, "")
		put(slate, "  RECENT HEARTBEATS")
		put(slate, "  "+strings.Repeat("─", w-4))
		format := "  %12v  %9v  %12v  %12v  %9v"
		put(ice, fmt.Sprintf(format, "Tick", "Online", "p95", "p99", "Queue max"))
		n := min(6, len(h.samples), max(0, d.height-len(lines)-2))
		for _, s := range h.samples[len(h.samples)-n:] {
			put("", fmt.Sprintf(format, s.Ticks, s.Online, millis(s.P95), millis(s.P99), s.Queue))
		}
	}
	cadence := "1 s samples"
	if h.sparse {
		cadence = "Events + 60 s heartbeat"
	}
	if v.Event == "legacy" {
		cadence = "60 s heartbeat  /  file time"
	}
	put(slate, fitCell("  "+cadence, w-len(footer)-2)+footer)
	return lines
}
