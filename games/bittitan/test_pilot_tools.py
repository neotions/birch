import io
import json
import unittest
from unittest.mock import patch

import pilot_advisor
import pilot_calibration


class PilotTools(unittest.TestCase):
    @patch("urllib.request.urlopen")
    def test_two_team_request(self, send):
        packet = b"50 80" + b" -1 0 0" * 5
        send.return_value = io.BytesIO(b'{"answers":{"blue":{"choice":"D"},"red":{"choice":"A"}}}')
        self.assertEqual(pilot_advisor.decide(packet, "test"), b"DA")
        body = json.loads(send.call_args.args[0].data)
        self.assertEqual(set(body["questions"]), {"blue", "red"})
        self.assertIn("Blue score 50, red 80", body["input"])
        send.return_value = io.BytesIO(b'{"answers":{"blue":{"choice":"XX"},"red":{"choice":"A"}}}')
        with self.assertRaises(ValueError):
            pilot_advisor.decide(packet, "test")

    def test_calibration(self):
        def record(source, length, count, arena=0):
            hist = [0] * 121
            hist[length] = count
            return (f"PILOTS1 {arena} 0 {source} 15 6000 4000 3000 1250 5 1 2500 "
                    + " ".join(map(str, hist)))

        bot = record(0, 15, 100)
        human = record(1, 21, 50)
        separate = list(pilot_calibration.summarize([bot, human, record(1, 21, 50, 1)]))
        self.assertFalse(any("Test burst" in row for row in separate))
        together = list(pilot_calibration.summarize([bot, human, human]))
        self.assertIn("burstTicks=16", together[-1])
        stable = list(pilot_calibration.summarize([bot, record(1, 14, 200)]))
        self.assertIn("Keep", stable[-1])


if __name__ == "__main__":
    unittest.main()
