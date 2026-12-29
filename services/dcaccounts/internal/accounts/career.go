package accounts

import (
	"errors"
	"strconv"
	"strings"
)

// XP is stored in quarters so 25% awards never depend on batch boundaries.
const DailyLimit = 3000 * 4

var actionXP = [...]int64{200, 100, 250, 25, 500, 1000}
var milestones = [...]int{10, 25, 50, 100, 250, 500}
var vehicleMilestones = [...]int{2, 5, 10, 20, 50, 100}
var bonuses = [...]int64{2400, 2400, 3600, 4800, 12000, 24000}

func (c *Career) Award(gun, kind int, ai bool) error {
	if gun < -1 || gun >= len(c.Guns) || kind < 0 || kind >= len(actionXP) {
		return errors.New("invalid award")
	}
	xp := actionXP[kind]
	if ai {
		xp = min(xp, DailyLimit-c.Used)
		c.Used += xp
	} else {
		xp *= 4
	}
	c.XP += xp
	if gun >= 0 && kind >= 1 && kind <= 3 {
		c.Guns[gun] += xp
		anti := gun == 5 || gun == 6 || gun == 8 || gun == 11
		if !ai && ((anti && kind == 2) || (!anti && kind == 1)) {
			c.Counts[gun]++
			targets := milestones
			if anti {
				targets = vehicleMilestones
			}
			for i, n := range targets {
				if c.Counts[gun] == n {
					bonus := bonuses[i] * 4
					c.XP += bonus
					c.Ranked += bonus
				}
			}
		}
	}
	if !ai {
		c.Ranked += xp
	}
	return nil
}

func ValidKit(kit int) bool {
	// For each sidearm, each hero has three original 160-code blocks and one appended sticky block.
	if kit < 0 || kit >= 2*6*4*160 {
		return false
	}
	p, a := (kit%160)/10, kit%10
	return (p <= 4 || p == 7 || p == 10 || p >= 12 && p <= 14) && (a == 5 || a == 6 || a == 8 || a == 9)
}

type Reward struct {
	Account, Receipt string
	Gun, Kind        int
}

// Official accepts events only from a running native room. The same event
// remains idempotent across a reader restart, while two rooms may share the
// same round and event numbers.
func (s *Service) Official(instance, event string) error {
	fields := strings.Fields(event)
	if instance == "" || len(fields) != 5 {
		return errors.New("invalid reward event")
	}
	var values [5]int
	for i, field := range fields {
		n, err := strconv.Atoi(field)
		if err != nil || strconv.Itoa(n) != field {
			return errors.New("invalid reward value")
		}
		values[i] = n
	}
	if values[0] <= 0 || values[1] < 0 || values[2] <= 0 || values[3] < -1 || values[3] >= WeaponCount || values[4] < 0 || values[4] >= len(actionXP) {
		return errors.New("invalid reward bounds")
	}
	return s.store.Record(Reward{
		Account: fields[0], Receipt: instance + "/" + fields[1] + "/" + fields[2],
		Gun: values[3], Kind: values[4],
	})
}
