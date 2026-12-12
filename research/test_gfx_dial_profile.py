"""Physical trace format and calibration checks using invented switch values."""
import unittest

from gfx_dial_profile import MARKER, TRIAL_MARKER, ROW, UNKNOWN, Row, calibrate, header, read_rows


def sweep():
    # Deliberately non-monotonic. Neither component alone gives a position.
    order = list(range(19)) + list(range(17, -1, -1)) + [9, 10]
    points = [Row(0, 0, 9, (i * 3 + 1) % 5, i // 5, 32, 1, 1, 4, 11, 100, 0, 7, 0)
              for i in order]
    still = points[-1]
    points += [still._replace(iso_code=0, iso=0, automatic=1),
               still._replace(mode=5, exposure=2),
               *(still._replace(blocked=flag) for flag in (1, 2, 8, 16)),
               still._replace(lock=0), still._replace(lock=0, capture=0, blocked=64)]
    return [row._replace(start=i * 500, end=i * 500 + 400) for i, row in enumerate(points)]


def encode(rows):
    return MARKER + b''.join(ROW.pack(*r) for r in rows) + b'END1'


class ProfileTest(unittest.TestCase):
    def test_complete_card_and_ram_agree(self):
        data = encode(sweep())
        rows = read_rows(data)
        pairs, context = calibrate(rows)
        self.assertEqual(len(pairs), 19)
        self.assertEqual(context, (32, 1, 1, 4, 7))
        self.assertEqual(header(data), header(data[len(MARKER):-4]))
        self.assertEqual(header(data), header(TRIAL_MARKER + data[len(MARKER):]))
        self.assertNotIn('local_dial', header(None))

    def test_ambiguous_or_reversed_sweeps(self):
        rows = sweep()
        for idx, bad in ((3, rows[4]), (19, rows[16]), (38, rows[8]),
                         (6, rows[6]._replace(first=UNKNOWN)),
                         (12, rows[12]._replace(iso=200))):
            with self.subTest(index=idx), self.assertRaises(ValueError):
                calibrate(rows[:idx] + [bad] + rows[idx + 1:])
        with self.assertRaises(ValueError):
            calibrate([r._replace(second=0) for r in rows])
        with self.assertRaises(ValueError):
            calibrate(rows + rows)

    def test_missing_controls_and_torn_exports(self):
        rows = sweep()
        for idx in range(39, len(rows)):
            with self.subTest(index=idx), self.assertRaises(ValueError):
                calibrate(rows[:idx] + rows[idx + 1:])
        for data in (MARKER, TRIAL_MARKER, encode(rows)[:-4], encode(rows)[1:], encode(rows[::-1])):
            with self.assertRaises(ValueError):
                header(data)

    def test_controls_must_follow_the_sweep_with_parked_dial(self):
        rows = sweep()
        for index in (39, 40, -2, -1):
            with self.subTest(row=index), self.assertRaises(ValueError):
                changed = rows.copy()
                changed[index] = changed[index]._replace(first=99)
                calibrate(changed)
        with self.assertRaisesRegex(ValueError, 'Missing menu'):
            calibrate([rows[41]] + rows[:41] + rows[42:])
        with self.assertRaises(ValueError):
            calibrate([r._replace(iso_code=58) for r in rows[:39]] + rows[39:])

    def test_single_available_switch(self):
        rows = [r._replace(first=10 * r.first + r.second, second=UNKNOWN) for r in sweep()]
        self.assertEqual(len(calibrate(read_rows(encode(rows)))[0]), 19)


if __name__ == '__main__':
    unittest.main()
