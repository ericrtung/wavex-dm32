# Avoiding LCD flicker

The radio's LCD scans out while the firmware writes pixels. Clearing a region on the LCD and then drawing text or icons over it can show a blank patch, even if the final image is identical. The browser demo and simulator screenshots can hide these intermediate writes. See [issue #74](https://github.com/uv32-wavex/wavex-dm32/issues/74) and [PR #80](https://github.com/uv32-wavex/wavex-dm32/pull/80).

## Draw the final pixels once

- For live text, use `gfx_text_box()` for one label, `gfx_text_panel()` for several, or `gfx_text_round()` when the background has rounded corners. These compose the background and glyphs one scanline at a time in RAM. The background still erases stale pixels when text shrinks or disappears, but isn't sent as a separate pass.
- For mixed content, compose one scanline in RAM with helpers like `gfx_round_row()` and `gfx_text_row()`, then send it with `gfx_row()`. Include the highlight, icons, and separators in the final pixels; don't paint a base layer to the LCD and then overwrite it. No full-screen framebuffer is needed. See [graphics helpers](../src/gfx.h) and [menu rendering](../src/ui.c).
- Keep screen entry separate from updates. `app_title()` clears the screen; use it on entry, not for a timer tick, a value change, or Up/Down within a list. For lists, update the old and new selection rows (including affected separators), repaint visible rows when the viewport shifts, and refresh any selection-dependent hint separately. Use the shared list renderer and navigation where possible.
- Redraw only what changed when practical. For fixed-position meter segments, paint each segment in place without clearing the meter or repainting its static labels. For content that moves, make sure the final redraw also covers its old bounds.

## Check a new or revised screen

```sh
make sim
sh tests/flicker_test.sh
SIM_FLASH=/nonexistent SIM_FLICKER=2 build/sim \
  'open:18 watchkeys down down down down down up' /dev/null
```

The last command opens Tools before enabling keypress tracing with `watchkeys`. `SIM_FLICKER=2` reports the bounds of affected pixels. The probe flags pixels whose first write differs from both their starting and final colors and is followed by a different write. This catches clear-then-redraw, but it does not model LCD scan timing or catch every possible intermediate write.

Add a case to [the flicker suite](../tests/flicker_test.sh) for a new live update (`t:<milliseconds>`) or navigation path (`watchkeys`). Exercise both directions, page boundaries and wraparound for lists, and transitions to shorter or empty values where relevant. Expect `flicker: 0 pixels` for in-place updates, and check the final image for stale pixels, clipping, or incorrect selection. Verify on a physical radio when possible: composing rows removes the blanking pass but does not synchronize writes with the panel's refresh.