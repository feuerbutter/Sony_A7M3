"""Check a private ILCE-7M3 dial observation and derive a local position table."""
import argparse
from pathlib import Path
from typing import NamedTuple
import re
import struct


class Row(NamedTuple):
    start: int
    end: int
    samples: int
    first: int
    second: int
    mode: int
    lock: int
    capture: int
    exposure: int
    iso_code: int
    iso: int
    automatic: int
    layer: int
    blocked: int

    @property
    def pair(self):
        return self.first, self.second

    @property
    def context(self):
        return self.mode, self.lock, self.capture, self.exposure, self.layer


ROW = struct.Struct('<3I10iI')
UNKNOWN = 2**31 - 1
MARKER = b'A7 GFX dial observation v1\n'


def read_rows(data):
    if data.startswith(MARKER):
        if not data.endswith(b'END1'):
            raise ValueError('The card marker does not contain a finished observation')
        data = data[len(MARKER):-4]
    if not data or len(data) % ROW.size or len(data) > 256 * ROW.size:
        raise ValueError('Expected 1 to 256 complete dial trace rows')
    rows = [Row(*values) for values in ROW.iter_unpack(data)]
    prev = -1
    for r in rows:
        if r.start <= prev or r.end < r.start or r.samples < 1 or r.end > 181000:
            raise ValueError('Invalid or unordered timestamps in trace')
        if r.end - r.start > (r.samples - 1) * 125:
            raise ValueError('Missing samples inside a hold')
        prev = r.end
    return rows


def calibrate(rows):
    # The two extra holds after the sweep check the centre and the positive
    # direction independently. Both ends of the sweep are captured once.
    holds = [r for r in rows if r.samples >= 5 and r.end - r.start >= 250]
    matches = []
    for start in range(len(holds) - 38):
        sweep = holds[start:start + 39]
        base = sweep[0]
        if (UNKNOWN in base.context or base.exposure <= 0 or base.layer < 0 or
                any(r.context != base.context or r.blocked or r.automatic or
                    r.iso != 100 or r.iso_code != base.iso_code for r in sweep)):
            continue
        pairs = [r.pair for r in sweep[:19]]
        if len(set(pairs)) != 19 or (UNKNOWN, UNKNOWN) in pairs:
            continue
        if any(len({p[i] == UNKNOWN for p in pairs}) > 1 for i in (0, 1)):
            continue
        if [r.pair for r in sweep[19:]] != pairs[17::-1] + pairs[9:11]:
            continue
        matches.append((pairs, base))
    if len(matches) != 1:
        raise ValueError('Need one repeatable M / ISO 100 sweep from -3 to +3 and back, then 0 and +1 click')
    positions, base = matches[0]
    idle = [r for r in holds if r.context == base.context and not r.blocked]
    if not any(r.automatic == 1 and r.iso_code in (0, 58) for r in idle):
        raise ValueError('Missing M / Auto ISO control')
    if not any(r.mode != base.mode and r.exposure != base.exposure and
               UNKNOWN not in r.context and not r.blocked for r in holds):
        raise ValueError('Missing other exposure mode control')
    for bit, name in [(1, 'menu'), (2, 'Fn'), (8, 'playback'), (16, 'movie')]:
        if not any(r.blocked & bit for r in rows):
            raise ValueError('Missing ' + name + ' control')
    if not any(r.mode == base.mode and r.lock not in (UNKNOWN, base.lock) and
               r.capture == base.capture for r in rows):
        raise ValueError('Missing half-press control')
    if not any(r.mode == base.mode and r.capture not in (UNKNOWN, base.capture)
               and r.blocked & 64 for r in rows):
        raise ValueError('Missing active shutter control')
    return positions, base.context


def header(data):
    if data is None:
        return '#define A7_DIAL_LOCAL_PROFILE 0\n'
    positions, context = calibrate(read_rows(data))
    pairs = ', '.join('{%d,%d}' % pair for pair in positions)
    values = ', '.join(str(x) for x in context)
    return ('static const struct a7_dial_profile local_dial = {{' + pairs + '}, ' + values +
            '};\n#define A7_DIAL_LOCAL_PROFILE (&local_dial)\n')


def verify_reader(root, obj, view):
    """Resolve every named getter against the supplied 4.04 ELF files offline."""
    code = (root / 'payloads/a7-fl-dial-source.c').read_text()
    calls = re.findall(r'GET\([^,]+, (obj|view), "([^"]+)"\)', code)
    if not calls:
        raise ValueError('No camera input methods found')
    for library, name in calls:
        if name not in {'obj': obj, 'view': view}[library].symbols:
            raise ValueError('Missing camera input method ' + name)
    # The 4.04 key dictionary stores (input identifier, relocated name) pairs.
    switches = {0x70d2: b'KEY_SLI_EV_COMPENSATION', 0x70d3: b'KEY_SLI_EV_COMPENSATION2',
                0x7025: b'KEY_POS_MODE_DIAL', 0x1f1: b'KEY_TACT_LOCK', 0xa7: b'KEY_TACT_CAP'}
    for identifier, name in switches.items():
        name += b'\0'
        for kind, offset, va, _, size, *_ in obj.segments:
            if kind != 1:
                continue
            pos = obj.data.find(name, offset, offset + size)
            if pos >= 0 and struct.pack('<II', identifier, va + pos - offset) in obj.data:
                break
        else:
            raise ValueError('Unconfirmed switch identifier for ' + name[:-1].decode())
    return len(calls)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('trace', type=Path, nargs='?')
    ap.add_argument('--prepare-card', type=Path, metavar='DIRECTORY',
                    help='Create an opt-in marker in a card root. Refuse an existing file.')
    ap.add_argument('--rows', action='store_true', help='Print relative time and raw control readings')
    args = ap.parse_args()
    try:
        if bool(args.trace) == bool(args.prepare_card):
            ap.error('Choose an observation file or --prepare-card DIRECTORY')
        if args.prepare_card:
            target = args.prepare_card / 'A7DIAL.BIN'
            with target.open('xb') as output:
                output.write(MARKER)
            print('Created', target)
            return
        rows = read_rows(args.trace.read_bytes())
        if args.rows:
            print(' '.join(Row._fields))
            for row in rows:
                print(*row)
        positions, _ = calibrate(rows)
    except (ValueError, OSError) as e:
        ap.error(str(e))
    print('Consistent sweep and control readings. Physical validation still required.')
    for i, pair in enumerate(positions):
        print(f'{i - 9:+d} clicks  {pair}')


if __name__ == '__main__':
    main()
