# Current GFX work

The maintained source is this fork. The original project remains the upstream remote. The fork maintainer owns the GFX changes.

- `main` at `3760db9` preserves the working Fn v4 selector and nine GFX looks on the upstream `5dc649e` base. The source rebuild with matching local inputs reproduced the working module exactly.
- `feature/gfx-exposure-dial` adds an opt-in selector with simulated input. The dial-off build also reproduced the Fn v4 module exactly. The dial-on ARM flow and simulated cold boot passed, including an explicit refresh after leaving a same-base SD recipe. Host storage and session checks passed with ASan and UBSan.
- Keep the physical binding disabled pending the [dial observations](../docs/gfx-dial.md#remaining-hardware-work). No hardware validation or deployment was performed for this experiment.

Keep private calibration, backups, local build evidence and deployment tools outside the public changes. Release references in the inherited documentation belong to the upstream project.
