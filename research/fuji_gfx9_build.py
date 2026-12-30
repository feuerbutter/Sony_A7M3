#!/usr/bin/env python3
"""Compile and ARM-QEMU-verify the 9-look Fujifilm GFX ETERNA 55 a7fl.so module."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'research'))
from elf32 import ELF
from native_adjust_fixture import PIECES, STUBS, SHA as CAUTION_SHA
from creative_dispatch import VIEW_SHA

BASE = 0x40000000
OUT = ROOT / '.lab/native-module-fuji-gfx9'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def array(name, values, kind='uint8_t'):
    rows = [','.join(str(x) for x in values[i:i + 24]) for i in range(0, len(values), 24)]
    return f'static const {kind} {name}[{len(values)}]={{\n' + ',\n'.join(rows) + '\n};\n'


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, **kw)


def dial_guest_sections(obj, view, out, sections):
    """Keep the original 4.04 read-only getters in the private QEMU guest only."""
    asm = ''
    getters = [
        ('dial_cache', obj, '_ZN10InfraInput20GetPhyKeyStatusCacheEiP21_InfraInputPhyKeyData'),
        ('dial_numeric', view, '_ZN14CmnViewIsoUtil11getISOtoIntEi'),
        ('dial_auto', view, '_ZN14CmnViewIsoUtil9isAutoActEi'),
    ]
    for label, lib, name in getters:
        sym = lib.symbols[name]
        addr = sym['value'] & ~1
        (out / (label + '.bin')).write_bytes(lib.read(addr, sym['size']))
        sections.append((BASE + addr, label))
        asm += (f'.section .{label},"ax"\n.global {label}\n.thumb\n.thumb_func\n'
                f'{label}: .incbin "{label}.bin"\n')
    # The cache getter calls a binary search. The ISO converter reads a table
    # of 60 (code, ISO) pairs through one relocated data pointer.
    (out / 'dial_find.bin').write_bytes(obj.read(0x884550, 0x3c))
    slot = 0x8e8c6c
    (out / 'dial_scale.bin').write_bytes(view.read(view.word(slot), 60 * 8))
    sections.extend([(BASE + 0x884550, 'dial_find'), (BASE + slot, 'dial_scale_ptr')])
    return asm + ('.section .dial_find,"ax"\n.incbin "dial_find.bin"\n'
                  '.section .dial_scale_ptr,"a"\n.word dial_scale\n'
                  '.section .rodata,"a"\n.balign 4\ndial_scale: .incbin "dial_scale.bin"\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--usr', type=Path, required=True)
    ap.add_argument('--bundle', type=Path, default=ROOT / '.lab/native-fl-01')
    ap.add_argument('--capture-look-proof', type=Path, default=ROOT / '.lab/lut3d-capture-look/proof.json')
    ap.add_argument('--out', type=Path, default=OUT)
    ap.add_argument('--fn-creative-style', action='store_true',
                    help='Enable Creative Style Fn Menu hook (A7_FL_CS_HOOK) and v2 fn locale proofs')
    dial = ap.add_mutually_exclusive_group()
    dial.add_argument('--gfx-dial', action='store_true', help='Test the selector with normalized input')
    dial.add_argument('--gfx-dial-observe', action='store_true',
                      help='Observe the physical switches in RAM without selecting looks')
    dial.add_argument('--gfx-dial-trial', action='store_true',
                      help='Allow a session-only trial after a measured sweep and explicit trial export')
    dial.add_argument('--gfx-dial-trace', type=Path,
                      help='Build a local candidate from a validated two-way physical sweep')
    ap.add_argument('--preview-cycle-ms', type=int, default=300,
                    help='Preview refresh bounce duration in milliseconds (default 300; e.g. 50 for fast Fn switching)')
    ap.add_argument('--preview-temp-style', type=int, default=7,
                    help='Temporary @M00B #38 Creative Style code during refresh bounce (default 7=Clear; 4=Portrait, 3=Neutral)')
    ap.add_argument('--hide-menu-entry', action='store_true',
                    help='Hide Creative Look & Import from SD card in MENU; control looks purely via Creative Style (Fn + Exposure Dial)')
    args = ap.parse_args()
    observe = args.gfx_dial_observe or args.gfx_dial_trial
    native = observe or args.gfx_dial_trace is not None
    mode = 'candidate'
    if observe:
        mode = 'trial' if args.gfx_dial_trial else 'observe'
    args.gfx_dial = args.gfx_dial or native
    if args.gfx_dial and not args.fn_creative_style:
        ap.error('Dial options require --fn-creative-style')
    if native:
        from gfx_dial_profile import header, verify_reader
        try:
            dial_header = header(args.gfx_dial_trace.read_bytes() if args.gfx_dial_trace else None)
        except (OSError, ValueError) as exc:
            ap.error(str(exc))
    if native and args.out == OUT:
        args.out = ROOT / '.lab' / ('native-module-fuji-gfx9-dial-' + mode)
    elif args.gfx_dial and args.out == OUT:
        args.out = ROOT / '.lab/native-module-fuji-gfx9-dial'
    elif args.fn_creative_style and args.out == OUT:
        args.out = ROOT / '.lab/native-module-fuji-gfx9-fn'

    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    (out / 'proof.json').unlink(missing_ok=True)

    # 1. Verify fresh runtime, bootstrap, dialog, preview-cycle, and Fuji-9 locale proofs
    runtime_dir = ROOT / '.lab/native-fl-runtime'
    for p in runtime_dir.glob('*.bin'):
        shutil.copyfile(p, out / p.name)
    shutil.copyfile(runtime_dir / 'native.S', out / 'runtime.S')

    originals = [(args.bundle / f'{p:08x}.bin').read_bytes() for p in range(0x30004, 0x30008)]
    base_lut = (args.bundle / 'candidate.bin').read_bytes()
    codec = (args.bundle / 'codec.bin').read_bytes()
    if any(len(t) != 1280 for t in originals + [base_lut]) or len(codec) != 771:
        raise ValueError('Invalid factory LUT bundle lengths')

    cap_proof_path = args.capture_look_proof.resolve()
    cap_proof = json.loads(cap_proof_path.read_text())
    cap_tables = cap_proof['capture_candidates']
    if [t['property'] for t in cap_tables] != ['0x30005', '0x30006']:
        raise ValueError('Both capture tables required')

    header = '#include <stdint.h>\nstatic const uint8_t a7_pkg_original[4][1280]={\n'
    header += ',\n'.join('{' + ','.join(str(x) for x in t) + '}' for t in originals) + '\n};\n'
    header += array('a7_pkg_original_crc', [zlib.crc32(t) for t in originals], 'uint32_t')
    header += array('a7_pkg_base', base_lut) + f'static const uint32_t a7_pkg_base_crc={zlib.crc32(base_lut)}u;\n'
    header += array('a7_pkg_expand', struct.unpack('<129H', codec[:258]), 'uint16_t')
    header += array('a7_pkg_compress', codec[258:])
    header += array('a7_pkg_original_sha', hashlib.sha256(originals[0]).digest())
    header += 'static const char a7_pkg_build[24]="37114_13.2026020901";\n'
    for i, t in enumerate(cap_tables, 1):
        tbl = (cap_proof_path.parent / t['file']).read_bytes()
        if len(tbl) != 1280 or sha(tbl) != t['candidate_sha256'] or sha(originals[i]) != t['original_sha256']:
            raise ValueError('Capture table mismatch with machine originals')
        header += array(f'a7_pkg_capture{i}', tbl)
    (out / 'a7-fl-module-data.h').write_text(header)

    # 2. Extract Sony 4.04 CautionConfig & viewUnified2 fragments for bare-metal ARM QEMU test
    caution = ELF(args.usr / 'lib/CautionConfig.so')
    view = ELF(args.usr / 'lib/viewUnified2.so')
    if sha(caution.data) != CAUTION_SHA or sha(view.data) != VIEW_SHA:
        raise ValueError('Pinned original 4.04 libraries required')
    if native:
        from fuji_gfx9_generate import OBJ_SHA
        objlib = ELF(args.usr / 'lib/libObj.so')
        if sha(objlib.data) != OBJ_SHA:
            raise ValueError('Expected the original 4.04 camera input library')
        reader_symbols = verify_reader(ROOT, objlib, view)
        if observe:
            fs = ELF(args.usr / 'lib/libInfraFsys.so')
            if not {'pf2_fseek', 'pf2_fwrite'} <= fs.symbols.keys():
                raise ValueError('Missing SD observation export functions')
        (out / 'a7-fl-dial-profile.h').write_text(dial_header)
    sections = []
    assembly = '.syntax unified\n'
    if native:
        assembly += dial_guest_sections(objlib, view, out, sections)
    for va, size, name in PIECES:
        raw = caution.read(va, size)
        name = 'adjust_' + name
        (out / f'{name}.bin').write_bytes(raw)
        assembly += f'.section .{name},"ax"\n.incbin "{name}.bin"\n'
        sections.append((BASE + va, name))
    vt = bytearray(caution.read(0x918ec0, 268))
    for off in range(4, 268, 4):
        _, symbol = caution.relocations[0x918ec0 + off]
        val = symbol['value']
        struct.pack_into('<I', vt, off, BASE + val if val else 0)
    (out / 'adjust_vtable.bin').write_bytes(vt)
    assembly += '.section .adjust_vtable,"a"\n.incbin "adjust_vtable.bin"\n.section .adjust_got,"a"\n.word 0x40918ec0\n'
    sections.extend(((BASE + 0x918ec0, 'adjust_vtable'), (BASE + 0x9880b0, 'adjust_got')))
    for va, (dest, thumb) in STUBS.items():
        name = f'adjust_stub_{va:x}'
        sections.append((BASE + va, name))
        assembly += f'.section .{name},"ax"\n'
        dest = BASE + dest if isinstance(dest, int) else dest
        assembly += (f'.thumb\nldr.w ip,[pc,#4]\nbx ip\nnop\n.word {dest}\n' if thumb
                     else f'.arm\nldr ip,[pc,#0]\nbx ip\n.word {dest}\n')
    menu_ranges = {'lookup': (0x2f2764, 0x34), 'stock_get': (0x2f2a2a, 0x18), 'stock_set': (0x2f2844, 0x18),
                   'stock_invalid': (0x2f28a0, 0x14), 'dispatch_table': (0x72decc, 618 * 4)}
    if args.fn_creative_style:
        menu_ranges.update({
            'cs_pin_getter': (0x3f9798, 16),
            'cs_pin_set5':   (0x420d18, 16),
            'cs_pin_set1':   (0x420fb0, 16),
            'cs_pin_get7':   (0x4231f4, 16),
            'cs_pin_get4':   (0x4235f4, 16),
            'cs_pin_get1':   (0x4238ec, 16),
        })
    for name, (va, size) in menu_ranges.items():
        raw = view.read(va, size)
        (out / f'{name}.bin').write_bytes(raw)
        sections.append((BASE + va, name))
        assembly += f'.section .{name},"a' + ('x' if name != 'dispatch_table' else '') + '"\n'
        assembly += f'.global {name}\n' + ('.thumb\n.thumb_func\n' if name != 'dispatch_table' else '') + f'{name}: .incbin "{name}.bin"\n'
    raw = view.read(0x217c7c, 0xd6)
    (out / 'action.bin').write_bytes(raw)
    assembly += '.section .original_action,"ax"\n.thumb\n.global original_action\n.thumb_func\noriginal_action: .incbin "action.bin"\n'
    sections.append((BASE + 0x217c7c, 'original_action'))
    for name, va, target in [('action_select_menu', 0x216ea8, 'mock_action_select'),
                             ('action_select_category', 0x217144, 'mock_action_select'),
                             ('action_process', 0x216a18, 'mock_action_process')]:
        assembly += f'.section .{name},"ax"\n.thumb\nb.w {target}\n'
        sections.append((BASE + va, name))
    assembly += '.section .action_flag,"ax"\n.arm\nb mock_action_flag\n'
    sections.append((BASE + 0x15aae8, 'action_flag'))
    assembly += '''.section .factory,"ax"
.thumb
b.w mock_element_factory
.section .text.kernel_stack,"ax"
.arm
.global call_kernel_writer
call_kernel_writer:
 push {r4,lr}
 mov r4,sp
 ldr sp,=0x44000000
 push {r4,lr}
 ldr ip,=0x4040167c
 blx ip
 pop {r4,lr}
 mov sp,r4
 pop {r4,pc}
.section .note.GNU-stack,"",%progbits
'''
    sections.append((BASE + 0x403840, 'factory'))
    (out / 'nodes.S').write_text(assembly)
    for name, address in re.findall(r'^\.(\w+) (0x[0-9a-f]+) :', (runtime_dir / 'guest.ld').read_text(), re.M):
        sections.append((int(address, 16), name))
    (out / 'start.S').write_text((runtime_dir / 'start.S').read_text().replace('0x41000000', '0x43000000'))
    ld = ('ENTRY(_start)\nSECTIONS {\n. = 0x41000000;\n.text : { *(.text.start) *(.text*) }\n'
          '.rodata : { *(.rodata*) }\n.data : { *(.data*) }\n'
          '.bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .; }\n')
    ld += ''.join(f'.{name} {address:#x} : {{ *(.{name}) }}\n' for address, name in sorted(sections)) + '}\n'
    (out / 'guest.ld').write_text(ld)

    # 3. Compile freestanding PIC ARMv7 shared library: liba7-fl-module.so
    sources = [
        'payloads/a7-fl-module.c', 'payloads/a7-fl-runtime.c', 'payloads/a7-fl-runtime-prefs.c',
        'payloads/a7-fl-runtime-control.c', 'payloads/a7-fl-runtime-recovery.c', 'payloads/a7-fl-store.c',
        'payloads/a7-fl-capture.c', 'payloads/a7-fl-capture-controls.c',
        'payloads/a7-fl-fivepoint.c', 'payloads/a7-fl-worklog.c',
        'payloads/a7-fl-bootstrap.c', 'payloads/a7-fl-posix.c',
        'payloads/a7-fl-dialog.c', 'payloads/a7-fl-preview-cycle.c',
        'payloads/a7-fl-sd-recipe.c', 'payloads/a7-fl-sd-files.c',
        'payloads/a7-fl-custom.c', 'payloads/a7-fl-custom-store.c', 'payloads/a7-fl-custom-effective.c',
        'payloads/a7-fl-custom-session.c', 'payloads/a7-fl-custom-posix.c', 'payloads/a7-fl-custom-text.c',
        'research/native_adjust.c', 'research/native_menu.c',
    ]
    if args.fn_creative_style:
        sources.append('payloads/a7-fl-cs-hook.c')
    features = ('FUJI_GFX9 SIX_LOOKS FILM_CONTROLS CAPTURE_VIGNETTE CAPTURE_HALATION CAPTURE_GRAIN '
                'LOOK_BANKS LEICA_LOOK DUAL_LOOK CAPTURE_LOOK CAPTURE_CONTROLS '
                'SAVE_DIALOG PREVIEW_REFRESH SD_IMPORT CUSTOM_LOOKS SPATIAL_SETTINGS_ONLY').split()
    if args.fn_creative_style:
        features.append('CS_HOOK')
    if args.hide_menu_entry:
        if not args.fn_creative_style:
            ap.error('--hide-menu-entry requires --fn-creative-style')
        features.append('HIDE_MENU_ENTRY')
    if args.gfx_dial:
        sources.append('payloads/a7-fl-dial.c')
        features.append('GFX_DIAL')
    if native:
        sources += ['payloads/a7-fl-dial-source.c', 'payloads/a7-fl-dial-service.c']
        features.append('GFX_DIAL_NATIVE')
        if observe:
            features.append('GFX_DIAL_OBSERVE')
        if args.gfx_dial_trial:
            features.append('GFX_DIAL_TRIAL')
            sources.append('payloads/a7-fl-dial-learn.c')
    flags = [
        '-mcpu=cortex-a9', '-marm', '-mfloat-abi=soft', '-mno-unaligned-access',
        '-Os', '-Wall', '-Wextra', '-Werror', '-Wno-missing-field-initializers',
        '-ffreestanding', '-fno-builtin', '-fno-strict-aliasing', '-fPIC',
        '-fno-unwind-tables', '-fno-asynchronous-unwind-tables',
        *['-DA7_FL_' + f for f in features],
        '-DA7_FL_SD_IMPORT_TITLE=0x0204fdb5', '-DA7_FL_CUSTOM_TITLE_FIRST=0x0204fdb9',
        f'-DA7_FL_PREVIEW_CYCLE_NS={args.preview_cycle_ms * 1000000}',
        f'-DA7_FL_PREVIEW_TEMP_STYLE={args.preview_temp_style}',
        '-I', str(out), '-I', str(ROOT / 'payloads'), '-I', str(ROOT / 'research'),
        '-I', str(ROOT / '.lab/native-bootstrap'),
        '-I', str(ROOT / '.lab/native-save-dialog'),
        '-I', str(ROOT / '.lab/native-preview-cycle'),
    ]
    objects = []
    for i, src in enumerate(sources):
        obj = out / f'part-{i}.o'
        run(['arm-none-eabi-gcc', *flags, '-c', str(ROOT / src), '-o', str(obj)])
        objects.append(str(obj))
    target = out / 'liba7-fl-module.so'
    run(['arm-none-eabi-gcc', *flags, '-nostdlib', '-shared',
         '-Wl,--no-undefined,-Bsymbolic-functions,-z,noexecstack', *objects, '-lgcc', '-o', str(target)])

    # Verify zero undefined symbols and required exported symbol a7_fl_install
    undef = run(['arm-none-eabi-nm', '-u', str(target)], capture_output=True, text=True).stdout.strip()
    if undef:
        raise ValueError('Undefined symbols in liba7-fl-module.so:\n' + undef)
    syms = run(['arm-none-eabi-nm', '-D', '--defined-only', str(target)], capture_output=True, text=True).stdout
    if ' a7_fl_install\n' not in syms:
        raise ValueError('Missing exported a7_fl_install symbol')
    if (' a7_fl_dial_input\n' in syms) != args.gfx_dial:
        raise ValueError('Unexpected dial selector configuration')
    if (' a7_dial_trace_copy\n' in syms) != native:
        raise ValueError('Unexpected dial reader configuration')
    if (' a7_dial_learn\n' in syms) != args.gfx_dial_trial:
        raise ValueError('Unexpected session calibration configuration')
    print(f'BUILT {target} bytes={target.stat().st_size} sha256={sha(target.read_bytes())}')

    # 4. Run ARM QEMU Test 1 (full 9-look live flow) and Test 2 (torn worklog cold boot recovery on GFX ACROS)
    q_sources = [s for s in sources if s not in (
        'payloads/a7-fl-dialog.c', 'payloads/a7-fl-preview-cycle.c', 'payloads/a7-fl-custom-posix.c')]
    q_flags = [*flags, '-DA7_FL_SD_TEST']
    if args.fn_creative_style:
        q_flags.append('-DA7_FL_CS_HOOK_TEST')
    if native:
        q_sources.append('research/gfx_dial_fixture.c')

    for label, extra, marker in [
        ('flow', [], b'FUJI_GFX9_FLOW_PASSED'),
        ('cold-boot', ['-DA7_FL_TEST_FUJI9_COLD_BOOT'], b'FUJI_GFX9_COLD_BOOT_PASSED'),
    ]:
        elf_path = out / f'fuji9-{label}.elf'
        run(['arm-none-eabi-gcc', *q_flags, *extra, '-nostdlib', '-T', 'guest.ld',
             'start.S', 'runtime.S', 'nodes.S', str(ROOT / 'research/fuji_gfx9_harness.c'),
             *[str(ROOT / s) for s in q_sources], '-lgcc', '-o', str(elf_path)], cwd=out)
        r = run(['qemu-system-arm', '-M', 'virt', '-cpu', 'cortex-a15', '-m', '1024',
                 '-nodefaults', '-audio', 'none', '-nic', 'none', '-display', 'none', '-monitor', 'none',
                 '-serial', 'stdio', '-semihosting-config', 'enable=on,target=native',
                 '-device', f'loader,file={elf_path},cpu-num=0'], capture_output=True, timeout=45)
        log = r.stdout + r.stderr
        if observe and label == 'flow' and b'FAIL' not in log:
            # Use the bytes the ARM observer actually exported, not rows
            # synthesized by the Python decoder. No camera is attached to QEMU.
            from gfx_dial_profile import MARKER, TRIAL_MARKER, calibrate, read_rows
            match = re.search(rb'^DIAL_TEST_CARD ([0-9a-f]+)\r?$', log, re.M)
            if not match:
                raise ValueError('Missing simulated observation export')
            card = bytes.fromhex(match[1].decode())
            if not card.startswith(TRIAL_MARKER if args.gfx_dial_trial else MARKER):
                raise ValueError('Wrong marker on simulated card')
            positions, context = calibrate(read_rows(card))
            if positions != [((i * 13 + 7) % 5, i // 5) for i in range(19)] or context != (37, 0, 0, 4, 9):
                raise ValueError('The exported trace lost the switch order or idle context')
            (out / 'simulated-switches.bin').write_bytes(card)
            log = log[:match.start()] + b'GFX_DIAL_EXPORT_PASSED: ARM to host, 19 positions' + log[match.end():]
        (out / f'qemu-{label}.log').write_bytes(log)
        print(log.decode(errors='replace'), end='')
        if b'FAIL' in log or marker not in r.stdout:
            raise ValueError(f'QEMU {label} test failed')
        if args.gfx_dial and label == 'flow' and b'GFX_DIAL_SIMULATION_PASSED' not in r.stdout:
            raise ValueError('Missing QEMU dial simulation result')
        if native and label == 'flow' and b'GFX_DIAL_READER_PASSED' not in r.stdout:
            raise ValueError('Missing QEMU input reader result')
        if args.gfx_dial_trial and label == 'flow' and b'GFX_DIAL_TRIAL_PASSED' not in r.stdout:
            raise ValueError('Missing QEMU trial result')

    # 5. Run host Clang ASan+UBSan tests with -DA7_FL_FUJI_GFX9
    host_flags = ['-O2', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                  '-fno-omit-frame-pointer', *['-DA7_FL_' + f for f in features], '-I', str(ROOT / 'payloads')]
    run(['clang', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-DA7_CUSTOM_POSIX_TEST',
         '-DA7_FL_FILM_CONTROLS', '-DA7_FL_FUJI_GFX9', str(ROOT / 'research/custom_look_posix_test.c'),
         str(ROOT / 'payloads/a7-fl-custom-posix.c'), '-o', str(out / 'posix-test')])
    r = run([str(out / 'posix-test')], capture_output=True)
    (out / 'posix.log').write_bytes(r.stdout + r.stderr)

    run(['clang', *host_flags, str(ROOT / 'research/custom_look_session_test.c'),
         *[str(ROOT / f'payloads/a7-fl-custom{x}.c') for x in ('', '-store', '-effective', '-session')],
         str(ROOT / 'payloads/a7-fl-runtime-prefs.c'), str(ROOT / 'payloads/a7-fl-runtime.c'),
         '-o', str(out / 'session-test')])
    r = run([str(out / 'session-test')], capture_output=True)
    (out / 'session.log').write_bytes(r.stdout + r.stderr)
    print('HOST_ASAN_UBSAN_POSIX_AND_SESSION_PASSED')

    # 6. Write reproducible proof manifest
    tracked = sorted(set(sources) | {str(p.relative_to(ROOT)) for p in (ROOT / 'payloads').glob('*.h')} | {
        'research/fuji_gfx9_build.py', 'research/fuji_gfx9_harness.c', 'research/fuji_gfx9_generate.py',
        'research/native_adjust.h', 'research/native_menu.h', 'research/native_fl_runtime_harness.c',
    })
    if native:
        tracked += ['research/gfx_dial_profile.py', 'research/gfx_dial_fixture.c']
    proof = {
        'kind': 'a7m3-fuji-gfx9-module-v2-fn-cs' if args.fn_creative_style else 'a7m3-fuji-gfx9-module-v1',
        'module_sha256': sha(target.read_bytes()),
        'module_bytes': target.stat().st_size,
        'look_count': 9,
        'fn_creative_style_hook': bool(args.fn_creative_style),
        'hide_menu_entry': bool(args.hide_menu_entry),
        'preview_cycle_ms': args.preview_cycle_ms,
        'preview_temp_style': args.preview_temp_style,
        'looks': ['GFX ETERNA', 'GFX ETERNA-BB', 'GFX Classic Chrome', 'GFX Classic Neg.',
                  'GFX REALA ACE', 'GFX Velvia', 'GFX ASTIA', 'GFX PRO Neg.Std', 'GFX ACROS'],
        'userspace_only_no_kernel_module': True,
        'passed': True,
        'flash_ready': False,
        'normal_mode_verified': False,
        'source_sha256': {p: sha((ROOT / p).read_bytes()) for p in tracked},
        'artifact_sha256': {
            n: sha((out / n).read_bytes())
            for n in ('liba7-fl-module.so', 'fuji9-flow.elf', 'qemu-flow.log',
                      'fuji9-cold-boot.elf', 'qemu-cold-boot.log', 'posix.log', 'session.log',
                      'a7-fl-module-data.h')
        },
        'dependency_proof_sha256': {
            k: sha((ROOT / '.lab' / k).read_bytes())
            for k in (
                'native-fl-fuji9-fn-strings/proof.json' if args.fn_creative_style else 'native-fl-fuji9-strings/proof.json',
                'native-resource-fuji9-fn/report.json' if args.fn_creative_style else 'native-resource-fuji9/report.json',
                'lut3d-capture-look/proof.json',
                'native-bootstrap/compile-proof.json',
                'native-bootstrap-test/proof.json',
                'native-save-dialog/proof.json',
                'native-preview-cycle/proof.json',
                'native-setting-loader/proof.json',
                'native-install-test/proof.json',
                'native-wbi/proof.json',
            )
        },
    }
    if args.gfx_dial:
        proof.update(kind='a7m3-fuji-gfx9-fn-dial-simulation', dial_input='simulated',
                     physical_dial_verified=False)
    if native:
        proof.update(kind='a7m3-fuji-gfx9-fn-dial-' + mode, dial_input=mode,
                     dial_test_input='4.04 getters with simulated switch data, UI and timer',
                     dial_reader_symbols=reader_symbols, session_trial=bool(args.gfx_dial_trial))
        proof['artifact_sha256']['a7-fl-dial-profile.h'] = sha(dial_header.encode())
        if observe:
            proof['artifact_sha256']['simulated-switches.bin'] = sha(card)
    (out / 'proof.json').write_text(json.dumps(proof, ensure_ascii=False, indent=2) + '\n')
    print('FUJI_GFX9_MODULE_VERIFIED', target)


if __name__ == '__main__':
    main()
