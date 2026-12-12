# GFX looks on the exposure compensation dial

**Experimental, with simulated input.** The selector and Fn integration run in the ARM test environment. No physical dial reader is connected. The default build keeps Fn v4 unchanged.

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

For the full offline ARM harness, add `--gfx-dial` to the [Fn v4 build](../research/fuji_gfx9_build.py) with `--fn-creative-style --preview-cycle-ms 50 --preview-temp-style 4`, a local 4.04 userspace tree and prepared private inputs. The build records `dial_input=simulated`, `physical_dial_verified=false` and `flash_ready=false`. The harness checks all positions against the Fn and Creative Look menu values and the preview, Adobe RGB and sRGB tables. It tests settling, missing conditions, saved edits, an imported ACROS variant, Standard restoration and simulated cold boot.

## Remaining hardware work

The [input interface](../payloads/a7-fl-dial.h) expects one coherent reading on the UI thread every 50 ms. A future adapter must confirm the physical position in thirds of a stop, still-photo Manual mode, fixed ISO, idle live view and inactive compensation. Clear the relevant condition if unknown and send a null sample on suspension. A gap longer than 125 ms discards a pending change.

Before connecting that adapter, verify read-only position observations from −3 through 0 to +3 and back in fixed-ISO Manual. Confirm that the value follows all 19 physical positions even when metered exposure changes. An effective exposure correction or meter reading cannot establish that. Check mode transitions, Auto ISO, menu, playback, half-press, capture and wake separately. The software tests provide no evidence about those physical events.
