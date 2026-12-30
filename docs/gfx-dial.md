# GFX looks on the exposure compensation dial

**Calibrated exposure dial verified on hardware; v9 Live View badge and transition fixes awaiting camera test.** The optional 4.04 reader samples Sony's two exposure switch inputs. The calibrated candidate (`--gfx-dial-trace PATH`) runs from cold boot and can be built with `--hide-menu-entry` so looks are controlled via Creative Style (`Fn` + exposure dial). The default build keeps Fn v4 unchanged.

## v9 Live View & transition notes

- **Zero-flash 3DLUT refresh** ([`a7-fl-preview-cycle.c`](../payloads/a7-fl-preview-cycle.c)): pulses `SetColorDepth` (`ObjMsg(0x3100, 0x76aa)`, parameters `0x9a06..0x9a0b`, RED `0 -> +1 -> 0` over 50 ms) via `libObj.so` and pinned `libMWF.so` exports instead of bouncing `@M00B #38` (`SetColorMode`). `ColorMode` (`0x01070175`) stays on `Standard` with no `@M00B #40` redraw or style flash.
- **Live View badge sync** ([`a7-fl-cs-hook.c`](../payloads/a7-fl-cs-hook.c)): hooks `ACT_IconColorMode`'s writable vtable (`view_base + 0x8c77a8`, slots `0, 1, 31, 61, 80`) to track instances, update `acm + 0x1160`, and call `PAS_Icon::setIconId(acm + 0x1c0, target)` on Sony callbacks and every GFX/Standard switch, with a `GOT[0x8e4ce0]` fast-path for direct layout updates. Checks `0x01070762 == 0` in `cs_isp_state()` so Style Boxes 1–6 pass through untouched.
- **Hardware input fixes**: acquires/releases `InfraInput` once per session instead of per poll tick, masks the latched `getStillShootingStatus()` bit (`A7_SHOOTING`, bit `64`) after the first shutter press (real presses remain blocked by `lock` and `capture`), and starts the dial service during cold-boot `initialize_color()`.

## Dial positions

Use **0 for Standard**. Turn one click towards + for ETERNA or one click towards − for ACROS. Each further click follows the Fn order in that direction. A given position always targets the same look, even after a fast turn.

| Clicks from 0 | Towards + | Towards − |
| ---: | --- | --- |
| 0 | Standard | Standard |
| 1 | ETERNA | ACROS |
| 2 | ETERNA-BB | PRO Neg.Std |
| 3 | Classic Chrome | ASTIA |
| 4 | Classic Neg. | Velvia |
| 5 | REALA ACE | REALA ACE |
| 6 | Velvia | Classic Neg. |
| 7 | ASTIA | Classic Chrome |
| 8 | PRO Neg.Std | ETERNA-BB |
| 9 | ACROS | ETERNA |

Each click is one third of a stop on the [ILCE-7M3 dial](https://www.sony.com/electronics/support/e-mount-body-ilce-7-series/ilce-7m3/specifications). Both sides cover all nine GFX looks. The selector excludes other Sony styles, Style Boxes and imported recipes.

## When it can switch

- Only idle still-photo live view in Manual with confirmed fixed ISO and inactive exposure compensation qualifies. [Sony’s guide](https://helpguide.sony.net/ilc/1720/v1/en/contents/TP0001653135.html) explains why Auto ISO must retain compensation in Manual. A nonzero physical position can affect exposure when returning to Auto ISO or another exposure mode. Check the dial before changing modes.
- The first valid reading after startup, suspension, missing input or a mode change sets a baseline. The current look stays active until the dial moves. A choice made through Fn cancels a pending turn.
- A new position must stay stable for 100 ms. The selector sends one request through the same menu, preview, capture and preference code as Fn. Parked readings produce no writes. A rejected turn needs fresh movement. Unsaved edits and unavailable Creative Style selections block the request.

## Run the selector test without a camera

From the repository root with a C11 compiler, use

```sh
mkdir -p .lab
cc -std=c11 -Wall -Wextra -Werror -Ipayloads research/gfx_dial_test.c payloads/a7-fl-dial.c -o .lab/gfx-dial-test
.lab/gfx-dial-test
```

Run `python3 research/test_gfx_dial_profile.py` for the trace parser tests. They use invented values including a split encoding in which neither switch by itself identifies a position.

## Build choices

The [offline build](../research/fuji_gfx9_build.py) uses `--fn-creative-style --preview-cycle-ms 50 --preview-temp-style 4`, the original local 4.04 userspace tree and the private Fn v4 inputs. Choose at most one dial option. None of these commands installs a module.

| Extra option | Behaviour |
| --- | --- |
| None | Original Fn v4. No dial reader or timer. |
| `--gfx-dial` | Selector with normalized test input. |
| `--gfx-dial-observe` | Record control readings in RAM for three minutes. The dial cannot change a look. Optional export requires a prepared SD card and a menu action. |
| `--gfx-dial-trial` | Start in observation mode. A separate opt-in marker, successful export and valid sweep allow temporary selection in the same session. |
| `--gfx-dial-trace PATH` | Derive the 19-position table from a private observation. Build an experimental candidate with the reader and selector. No SD export. |

The results retain `physical_dial_verified=false` and `flash_ready=false`. A candidate built with synthetic data is for offline tests only. Never transfer a test profile to a camera.

## Session trial

This build is for a supervised hardware test where the operator can independently verify stills M and ISO 100. **Fn v4 cannot run this trial by reading a card.** The [learner](../payloads/a7-fl-dial-learn.c) uses only the switch values observed in RAM during this session. No switch codes are inferred from exposure compensation or imported from the card.

| Marker prepared on a fresh test card | Observation build | Trial build |
| --- | --- | --- |
| `--prepare-card` | Export only | Export only |
| `--prepare-trial-card` | Ignored | Export, then start selection only if calibration passes |
| No marker, unrelated contents or previous recording | Ordinary recipe import remains available | Ordinary recipe import remains available |

The trial requires a complete round trip, a centre and direction check, and the subsequent controls described below. A repeated position, a missing reverse step or a change in the parked pair during a stable live-view control rejects calibration. A failed export or close leaves selection disabled. An invalid sweep can still produce a completed trace for diagnosis.

The first eligible reading after closing the menu sets the baseline without selecting a look. In a supervised trial, move from the final +⅓ position to 0 for Standard, then try +⅓ for ETERNA and −⅓ for ACROS. Verify Fn agrees and automatic exposure modes remain unaffected. The mapping expires when the session ends. **A selected look can persist** because selection uses the usual Fn preference path. Select Standard before ending the trial if desired.

## Live PC Remote comparison

A physical ILCE-7M3 running Fn v4 was checked using Sony PC Remote and libgphoto2 2.5.34. The camera was set to stills M with ISO 100. The operator turned the dial to +1 EV, kept it there while changing modes to A and back to M, then returned it to zero. The host read settings only. The table lists the relevant changes during this comparison.

| Elapsed time | Exposure program | Reported compensation | PTP 0x5010 |
| ---: | --- | ---: | ---: |
| 0.0 s | M | 0 EV | 0 |
| 96.8 s | S, passing through | +1 EV | 1000 |
| 97.3 s | A | +1 EV | 1000 |
| 107.6 s | M, first reading after return | +1 EV | 1000 |
| 108.4 s | M | 0 EV | 0 |

The first +1 EV report arrived as the camera left M. On returning to M, the first reading still showed +1 EV. The next reported change was 0 EV about 0.8 seconds later. These times describe host readings. The operator confirmed the physical movements, but the clicks had no independent timestamps. The test did not measure the raw dial switches.

**Keep the PC Remote exposure field out of the dial selector.** It did not reliably identify the parked position in fixed-ISO M. This agrees with [Sony's description of exposure compensation](https://helpguide.sony.net/ilc/1720/v1/en/contents/TP0001653135.html). The result leaves the native switch pair untested. A card with only the 27-byte marker contains no measurements.

## Physical observation protocol

This procedure requires the observation or trial build already running in a supervised hardware test. No installer is included. Start with observation only to check the physical readings and controls.

1. For export only, run `python3 research/gfx_dial_profile.py --prepare-card CARD_ROOT` on a computer with a test card mounted. For a supervised selection trial, use `--prepare-trial-card` instead. Both create a new `A7DIAL.BIN` marker and refuse an existing file. Use the card in logical drive A. Keep the marker and all readings private.
2. Set still-photo M, fixed ISO 100 and the physical dial to −3. Start from the first camera menu initialization of the observer session. Close the menu and hold −3 for one second in idle live view. Keep the shutter released.
3. Advance **one click at a time** to +3, then return one click at a time to −3. Hold each position for about one second, including the endpoints. Go directly to 0 with no intermediate pause, hold, then move to +⅓ and hold. These last two readings check the centre and direction.
4. Leave the dial parked at **+⅓** for the rest of the recording. In still M, check a half-press and a normal capture separately. A capture will create a photograph on the test card. Check M with Auto ISO, another exposure mode such as A, Menu, Fn, playback and movie mode. Return to idle stills M at ISO 100 between checks. Give each state at least a second. Finish within three minutes. Also check that changing the metered scene alone leaves the physical switch pair unchanged.
5. After three minutes, with menu edits saved or cancelled, select **Import from SD card**. Only a matching empty marker permits export. The recording contains relative times, switch values, ISO, exposure mode and UI state. It contains no photographs or device identifiers. A trial can begin only after the file closes successfully.
6. On a computer, run `python3 research/gfx_dial_profile.py --rows PATH_TO_A7DIAL.BIN`. Check that the physical order and the labelled modes match the observed sequence. Reject missing, repeated or inconsistent positions. Passing the parser cannot certify which physical mode the operator selected.

For an in-memory diagnostic session, `a7_dial_status()` reports completion, missing input, timer failure, a different callback thread or a full trace. `a7_dial_trace_copy()` returns frozen rows. Each row is 56 bytes. The parser accepts a raw row array or a card recording with its marker and end tag.

## Input and validation limits

The [reader](../payloads/a7-fl-dial-source.c) uses named camera APIs and checks the physical switch pair, mode dial, shutter and view state on both sides of the model queries. ISO comes from the selected camera setting. Metered EV and effective exposure bias are never used as dial positions. Manual mode is identified by both the physical mode and the exposure mode recorded in the controlled sweep.

The [timer](../payloads/a7-fl-dial-service.c) requests a sample every 50 ms on the menu owner's thread. It stops if dispatch runs on a different thread. A gap longer than 125 ms cancels a pending turn. Unknown positions, Auto ISO, held shutter controls, busy views and inconsistent readings disarm the selector. The private table must contain 19 distinct, repeatable switch pairs. A single available switch is acceptable only if it identifies every position by itself.

The private ARM guest executes the original 4.04 key cache lookup, ISO conversion and Auto ISO check. The key records, model responses, view state, dispatcher, clock and SD card are simulated. A three-minute virtual sweep passes through the menu export and the desktop parser. The test checks Fn, menu, preview, sRGB and Adobe RGB tables in both directions. The exported `simulated-switches.bin` is a test fixture only.

The observation clock and the mode labels still need independent hardware checks. The software can confirm a repeatable baseline and a change of mode, but it cannot prove which mode the operator selected for the sweep. A real body must also confirm timing, all switch states, retained exposure behaviour, preview and capture results, menu priority and wake behaviour before daily use.
