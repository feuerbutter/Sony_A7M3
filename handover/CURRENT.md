# Current GFX work

The maintained source is this fork. The original project remains the upstream remote. The fork maintainer owns the GFX changes.

- `main` at `3760db9` preserves the working Fn v4 selector and nine GFX looks on the upstream `5dc649e` base. The source rebuild with matching local inputs reproduced the working module exactly.
- `feature/gfx-exposure-dial` includes the 4.04 reader, bounded observation, optional SD export and calibrated selection. Selectors use the Fn path. A private measurement supplies the switch table. No guessed physical positions are shipped.
- The optional [session trial](../docs/gfx-dial.md#session-trial) learns from the current RAM recording after successful SD export with a distinct trial marker. The ordinary marker stays observation-only. The mapping expires at shutdown. The normal Fn preference can retain the chosen look.
- The default Fn and observation-only builds reproduced their previous binaries exactly. All five build choices passed the ARM flow and simulated cold boot. The ARM guest now runs the original 4.04 cache lookup and ISO getters with simulated switch pairs, timers, UI and SD calls. The candidate used the guest's simulated export. Host storage and session checks passed with ASan and UBSan.
- A [live PC Remote comparison](../docs/gfx-dial.md#live-pc-remote-comparison) on Fn v4 confirmed that exposure compensation cannot reliably identify the physical dial position in fixed-ISO M. Keep that field out of the selector.
- The next step is the [native observation protocol](../docs/gfx-dial.md#physical-observation-protocol) in a supported instrumented session. First confirm thread affinity, stills M, fixed ISO, both switch readings and the SD result with the ordinary marker. No observer or trial has been deployed. Fn v4 cannot record this trace and the opt-in card marker alone contains no readings.

Keep private calibration, backups, local build evidence and deployment tools outside the public changes. Release references in the inherited documentation belong to the upstream project.
