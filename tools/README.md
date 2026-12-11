# tools

## headless-smoke.sh

Deterministic "does it actually draw a frame?" check for machines without a
GPU. It runs the renderer under Xvfb with Mesa's lavapipe driver, captures the
X root window twice, and verifies in pure Python that the orange-red triangle
is present.

```sh
tools/headless-smoke.sh              # use ./build
tools/headless-smoke.sh build        # explicit build directory
```

The script resolves the binary as `<build-dir>/src/ignis` first (the current
CMake layout) and falls back to `<build-dir>/ignis`. It exits `0` only if two
captures taken `0.4s` apart both contain at least `MIN_HOT_PIXELS` pixels
matching the triangle colour (`R > 120`, `R > G > B`, `R - B > 60`). The
triangle is a flat sRGB `#ffa065` (`255,160,101`); the bounding box is computed
from the captured PPM, so the window may sit anywhere in the root.

The script never resizes the window, which avoids the known post-resize
presentation freeze. Identical consecutive frames are treated as alive (the
triangle is static) as long as both contain hot pixels.

### Requirements

- `Xvfb` (`xvfb`)
- frame capture: `xwd` + `xwdtopnm` (`x11-apps`, `netpbm`), or `ffmpeg` with
  `x11grab`, or ImageMagick's `import`
- `python3` (standard library only)
- Mesa lavapipe: `/usr/share/vulkan/icd.d/lvp_icd*.json`
  (`mesa-vulkan-drivers`)

### Build prerequisites (Debian/Ubuntu)

Building SDL3 with the X11 backend needs the X11/XTEST development headers,
notably `libxtst-dev` and `libxkbcommon-x11-dev` (CMake otherwise fails with an
XTEST configure error). These are build-time packages for SDL, not something
the smoke test installs.

Per-frame artifacts are written to a temporary directory inside the build
directory and removed on exit.

### Environment

| Variable | Default | Meaning |
| --- | --- | --- |
| `DISPLAY_NUM` | `99` | First X display to try; occupied displays are skipped, up to `+9` |
| `MIN_HOT_PIXELS` | `1000` | Orange pixels required for a pass |
| `SMOKE_TIMEOUT` | `10` | Seconds to wait for the first frame |
| `LVP_ICD` | auto | Explicit path to `lvp_icd*.json` |
| `KEEP_ARTIFACTS` | `0` | `1` keeps the temporary logs and PPM frames |

### Exit status

- `0` -- pass (triangle visible in two consecutive frames)
- `1` -- preflight failure, app death, capture failure, or missing triangle
- Analyzer detail is printed on failure: hot-pixel count, bounding box, and the
  dominant colours found in the frame.
