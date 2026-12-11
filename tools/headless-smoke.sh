#!/usr/bin/env bash
#
# headless-smoke.sh -- verify that Ignis actually draws its first frame on a
# machine without a GPU.
#
# The renderer is launched under Xvfb with Mesa's lavapipe (llvmpipe) Vulkan
# driver, the X root window is captured with xwd, and the resulting PPM is
# analysed with a dependency-free Python parser.  A pass means at least
# MIN_HOT_PIXELS orange-red pixels were present in two captures separated by a
# short delay (i.e. the render loop is alive and presenting).
#
# Usage:
#   tools/headless-smoke.sh [build-dir]
#
# build-dir defaults to ./build; the binary is resolved as
# <build-dir>/src/ignis first (current CMake layout), then <build-dir>/ignis.
#
# Environment:
#   DISPLAY_NUM       first X display to try              (default 99)
#   MIN_HOT_PIXELS    orange pixels required for a pass    (default 1000)
#   SMOKE_TIMEOUT     seconds to wait for the first frame  (default 10)
#   LVP_ICD           explicit path to lvp_icd*.json
#   KEEP_ARTIFACTS=1  keep logs/frames instead of deleting them
#
# Exit status: 0 = pass, non-zero = preflight failure, app death, all-black
# frame, or triangle missing.

set -euo pipefail

SCREEN_W=1024
SCREEN_H=768
SCREEN_D=24
SETTLE=0.4

BUILD_DIR=${1:-./build}
MIN_HOT=${MIN_HOT_PIXELS:-1000}
STARTUP_TIMEOUT=${SMOKE_TIMEOUT:-10}

WORK=""
APP_PID=""
XVFB_PID=""
KEEP_ARTIFACTS=${KEEP_ARTIFACTS:-0}

cleanup() {
    local status=$?
    trap - EXIT INT TERM HUP

    if [[ -n "$APP_PID" ]] && kill -0 "$APP_PID" 2>/dev/null; then
        kill -TERM "$APP_PID" 2>/dev/null || true
        for _ in {1..20}; do
            kill -0 "$APP_PID" 2>/dev/null || break
            sleep 0.05
        done
        kill -KILL "$APP_PID" 2>/dev/null || true
    fi
    [[ -n "$APP_PID" ]] && wait "$APP_PID" 2>/dev/null || true

    if [[ -n "$XVFB_PID" ]] && kill -0 "$XVFB_PID" 2>/dev/null; then
        kill -TERM "$XVFB_PID" 2>/dev/null || true
        for _ in {1..20}; do
            kill -0 "$XVFB_PID" 2>/dev/null || break
            sleep 0.05
        done
        kill -KILL "$XVFB_PID" 2>/dev/null || true
    fi
    [[ -n "$XVFB_PID" ]] && wait "$XVFB_PID" 2>/dev/null || true

    if [[ -n "$WORK" && -d "$WORK" ]]; then
        if [[ "$KEEP_ARTIFACTS" == "1" ]]; then
            echo "smoke: artifacts kept in $WORK" >&2
        else
            rm -rf -- "$WORK"
        fi
    fi

    exit "$status"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP

die() {
    echo "ERROR: $*" >&2
    exit 1
}

# ---------------------------------------------------------------------------
# Preflight
# ---------------------------------------------------------------------------

if [[ ! -d "$BUILD_DIR" ]]; then
    die "build directory '$BUILD_DIR' does not exist (build first: cmake -B '$BUILD_DIR' -DCMAKE_BUILD_TYPE=Debug && cmake --build '$BUILD_DIR')"
fi
BUILD_DIR=$(cd -- "$BUILD_DIR" && pwd)

BIN=""
for candidate in "$BUILD_DIR/src/ignis" "$BUILD_DIR/ignis"; do
    if [[ -x "$candidate" ]]; then
        BIN=$candidate
        break
    fi
done
if [[ -z "$BIN" ]]; then
    die "no executable ignis binary in '$BUILD_DIR/src' or '$BUILD_DIR' (build first: cmake -B '$BUILD_DIR' -DCMAKE_BUILD_TYPE=Debug && cmake --build '$BUILD_DIR')"
fi

command -v Xvfb >/dev/null 2>&1 || die "Xvfb not found (install xvfb)"
command -v python3 >/dev/null 2>&1 || die "python3 not found (needed for frame analysis)"

CAPTURE=""
if command -v xwd >/dev/null 2>&1 && command -v xwdtopnm >/dev/null 2>&1; then
    CAPTURE=xwd
elif command -v ffmpeg >/dev/null 2>&1; then
    CAPTURE=ffmpeg
elif command -v import >/dev/null 2>&1; then
    CAPTURE=import
else
    die "no frame capture tool found (need xwd + xwdtopnm from x11-apps/netpbm, or ffmpeg, or ImageMagick's import)"
fi

LVP_ICD=${LVP_ICD:-}
if [[ -z "$LVP_ICD" ]]; then
    shopt -s nullglob
    icds=(/usr/share/vulkan/icd.d/lvp_icd*.json)
    shopt -u nullglob
    if (( ${#icds[@]} == 0 )); then
        die "lavapipe Vulkan ICD not found in /usr/share/vulkan/icd.d/lvp_icd*.json (install mesa-vulkan-drivers)"
    fi
    LVP_ICD=${icds[0]}
fi
[[ -r "$LVP_ICD" ]] || die "lavapipe ICD '$LVP_ICD' is not readable"

WORK=$(mktemp -d "${BUILD_DIR}/.headless-smoke.XXXXXX")

# ---------------------------------------------------------------------------
# Xvfb
# ---------------------------------------------------------------------------

xvfb_ready() {
    local num=$1
    if command -v xdpyinfo >/dev/null 2>&1; then
        xdpyinfo -display ":$num" >/dev/null 2>&1
    elif command -v xwd >/dev/null 2>&1; then
        xwd -display ":$num" -root -silent >/dev/null 2>&1
    else
        [[ -S "/tmp/.X11-unix/X$num" ]]
    fi
}

start_xvfb() {
    local num=$1
    local _
    Xvfb ":$num" -screen 0 "${SCREEN_W}x${SCREEN_H}x${SCREEN_D}" -nolisten tcp \
        >"$WORK/xvfb.log" 2>&1 &
    XVFB_PID=$!
    for _ in {1..50}; do
        if ! kill -0 "$XVFB_PID" 2>/dev/null; then
            XVFB_PID=""
            return 1
        fi
        if xvfb_ready "$num"; then
            return 0
        fi
        sleep 0.1
    done
    return 1
}

BASE_DISPLAY=${DISPLAY_NUM:-99}
[[ "$BASE_DISPLAY" =~ ^[0-9]+$ ]] || die "DISPLAY_NUM must be a display number, got '$BASE_DISPLAY'"

DISPLAY_NUM=""
for offset in {0..9}; do
    num=$((BASE_DISPLAY + offset))
    # Skip displays that are already taken (other jobs on shared CI hosts).
    if [[ -e "/tmp/.X${num}-lock" || -e "/tmp/.X11-unix/X${num}" ]]; then
        continue
    fi
    if start_xvfb "$num"; then
        DISPLAY_NUM=$num
        break
    fi
    if [[ -n "$XVFB_PID" ]]; then
        kill -TERM "$XVFB_PID" 2>/dev/null || true
        wait "$XVFB_PID" 2>/dev/null || true
        XVFB_PID=""
    fi
done
if [[ -z "$DISPLAY_NUM" ]]; then
    die "could not start Xvfb on displays :$BASE_DISPLAY..:$((BASE_DISPLAY + 9)) (see $WORK/xvfb.log)"
fi

export DISPLAY=":$DISPLAY_NUM"
export SDL_VIDEODRIVER=x11
export VK_ICD_FILENAMES="$LVP_ICD"
export VK_DRIVER_FILES="$LVP_ICD"

echo "smoke: binary=$BIN display=$DISPLAY icd=$(basename "$LVP_ICD") capture=$CAPTURE"

# ---------------------------------------------------------------------------
# Capture helpers
# ---------------------------------------------------------------------------

capture() {
    local out=$1
    local rc=1
    case "$CAPTURE" in
        xwd)
            xwd -root -silent 2>>"$WORK/capture.log" \
                | xwdtopnm 2>>"$WORK/capture.log" >"$out" && rc=0
            ;;
        ffmpeg)
            ffmpeg -hide_banner -loglevel error -f x11grab \
                -video_size "${SCREEN_W}x${SCREEN_H}" -i "${DISPLAY}.0" \
                -frames:v 1 -f image2 -y "$out" 2>>"$WORK/capture.log" && rc=0
            ;;
        import)
            import -silent -window root "$out" 2>>"$WORK/capture.log" && rc=0
            ;;
    esac
    if (( rc != 0 )); then
        rm -f -- "$out"
        return 1
    fi
    [[ -s "$out" ]]
}

# ---------------------------------------------------------------------------
# PPM analyser (pure Python, no third-party modules)
# ---------------------------------------------------------------------------

cat >"$WORK/analyze-ppm.py" <<'PY'
#!/usr/bin/env python3
"""Analyse a P6/P3 PPM for the Ignis headless smoke test.

Exit codes: 0 = triangle found, 2 = too few hot pixels, 3 = all black,
            1 = unreadable/unparseable PPM.
"""

import sys
from array import array


def error(msg):
    print(f"result=error msg={msg}")
    raise SystemExit(1)


def main(argv):
    if len(argv) not in (2, 3):
        error("usage: analyze-ppm.py FILE [MIN_HOT]")
    path = argv[1]
    min_hot = int(argv[2]) if len(argv) == 3 else 1000

    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except OSError as exc:
        error(f"cannot read {path}: {exc}")

    n = len(data)
    pos = 0

    def token():
        nonlocal pos
        while pos < n:
            c = data[pos]
            if c in b" \t\r\n":
                pos += 1
            elif c == 0x23:  # '#'
                while pos < n and data[pos] not in b"\r\n":
                    pos += 1
            else:
                break
        if pos >= n:
            error("truncated PPM header")
        start = pos
        while pos < n and data[pos] not in b" \t\r\n":
            pos += 1
        return data[start:pos]

    magic = token()
    if magic not in (b"P6", b"P3"):
        error("unsupported PPM magic " + magic.decode("latin-1"))
    try:
        width = int(token())
        height = int(token())
        maxval = int(token())
    except ValueError:
        error("invalid PPM header")
    if width <= 0 or height <= 0 or maxval <= 0:
        error("invalid PPM dimensions or maxval")

    # Exactly one whitespace byte separates the header from the raster.
    if pos < n and data[pos] in b" \t\r\n":
        if data[pos] == 0x0D and pos + 1 < n and data[pos + 1] == 0x0A:
            pos += 2
        else:
            pos += 1

    total = width * height
    step = 2 if maxval > 255 else 1

    if magic == b"P6":
        need = total * 3 * step
        if n - pos < need:
            error(f"truncated raster: need {need} bytes, have {n - pos}")
        if step == 1:
            raster = data[pos:pos + need]
        else:
            raster = array("H")
            raster.frombytes(data[pos:pos + need])
            if sys.byteorder == "little":
                raster.byteswap()
    else:
        try:
            raster = [int(v) for v in data[pos:].split()]
        except ValueError:
            error("invalid ASCII raster")
        if len(raster) < total * 3:
            error(f"truncated raster: need {total * 3} samples, have {len(raster)}")

    counts = {}
    hot = 0
    hot_r = hot_g = hot_b = 0
    min_x, min_y = width, height
    max_x = max_y = -1
    non_black = False
    x = 0
    y = 0
    scaled = maxval != 255
    half = maxval // 2

    it = iter(raster)
    for r, g, b in zip(it, it, it):
        if scaled:
            r = (r * 255 + half) // maxval
            g = (g * 255 + half) // maxval
            b = (b * 255 + half) // maxval

        key = (r << 16) | (g << 8) | b
        counts[key] = counts.get(key, 0) + 1

        if r > 8 or g > 8 or b > 8:
            non_black = True

        # Orange-red fill: bright red, ordered channels R > G > B, and a
        # clear red-minus-blue separation (tolerates sRGB-encoded output).
        if r > 120 and r > g > b and r - b > 60:
            hot += 1
            hot_r += r
            hot_g += g
            hot_b += b
            if x < min_x:
                min_x = x
            if x > max_x:
                max_x = x
            if y < min_y:
                min_y = y
            if y > max_y:
                max_y = y

        x += 1
        if x == width:
            x = 0
            y += 1

    print(f"format={magic.decode()} size={width}x{height} maxval={maxval} "
          f"pixels={total} unique_colors={len(counts)}")
    if hot:
        print(f"hot_pixels={hot} bbox={min_x},{min_y},{max_x},{max_y} "
              f"mean_hot=#{hot_r // hot:02x}{hot_g // hot:02x}{hot_b // hot:02x}")
    else:
        print("hot_pixels=0 bbox=none mean_hot=none")
    top = sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))[:6]
    print("dominant=" + " ".join(f"#{k:06x}:{v}" for k, v in top))

    if hot >= min_hot:
        print("result=pass")
        return 0
    if not non_black:
        print(f"result=black msg=frame is entirely black (0 hot pixels, need {min_hot})")
        return 3
    print(f"result=missing msg=only {hot} hot pixels (need {min_hot})")
    return 2


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
PY

# ---------------------------------------------------------------------------
# Launch and wait for the first frame
# ---------------------------------------------------------------------------

"$BIN" >"$WORK/app.log" 2>&1 &
APP_PID=$!

pass=0
attempt=0
deadline=$((SECONDS + STARTUP_TIMEOUT))
last_analysis=""

while (( SECONDS < deadline )); do
    if ! kill -0 "$APP_PID" 2>/dev/null; then
        app_status=0
        wait "$APP_PID" 2>/dev/null || app_status=$?
        echo "FAIL: ignis exited (status $app_status) before drawing a frame" >&2
        echo "--- ignis log ---" >&2
        cat "$WORK/app.log" >&2
        exit 1
    fi

    attempt=$((attempt + 1))
    frame="$WORK/frame-${attempt}.ppm"
    if capture "$frame"; then
        last_analysis="$WORK/analysis-${attempt}.txt"
        if python3 "$WORK/analyze-ppm.py" "$frame" "$MIN_HOT" >"$last_analysis" 2>&1; then
            first_analysis=$last_analysis
            pass=1
            break
        fi
    fi
    sleep 0.3
done

if (( pass == 0 )); then
    echo "FAIL: ignis did not draw the orange triangle within ${STARTUP_TIMEOUT}s" >&2
    if [[ -n "$last_analysis" && -f "$last_analysis" ]]; then
        echo "--- last frame analysis ---" >&2
        cat "$last_analysis" >&2
    else
        echo "(no frame could be captured; see $WORK/capture.log)" >&2
        cat "$WORK/capture.log" >&2 || true
    fi
    echo "--- ignis log (tail) ---" >&2
    tail -n 80 "$WORK/app.log" >&2 || true
    exit 1
fi

# ---------------------------------------------------------------------------
# Second capture: prove the render loop is still presenting
# ---------------------------------------------------------------------------

sleep "$SETTLE"

if ! kill -0 "$APP_PID" 2>/dev/null; then
    app_status=0
    wait "$APP_PID" 2>/dev/null || app_status=$?
    echo "FAIL: ignis exited (status $app_status) after the first frame but before the second capture" >&2
    echo "--- ignis log (tail) ---" >&2
    tail -n 80 "$WORK/app.log" >&2 || true
    exit 1
fi

second_frame="$WORK/frame-second.ppm"
second_analysis="$WORK/analysis-second.txt"
if ! capture "$second_frame"; then
    echo "FAIL: could not capture the second frame from $DISPLAY" >&2
    cat "$WORK/capture.log" >&2 || true
    exit 1
fi
if ! python3 "$WORK/analyze-ppm.py" "$second_frame" "$MIN_HOT" >"$second_analysis" 2>&1; then
    echo "FAIL: the triangle disappeared in the second frame" >&2
    echo "--- second frame analysis ---" >&2
    cat "$second_analysis" >&2
    exit 1
fi

if ! kill -0 "$APP_PID" 2>/dev/null; then
    echo "FAIL: ignis died after drawing two frames" >&2
    tail -n 80 "$WORK/app.log" >&2 || true
    exit 1
fi

hot1=$(sed -n 's/^hot_pixels=\([0-9]*\).*/\1/p' "$first_analysis")
bbox1=$(sed -n 's/^hot_pixels=[0-9]* bbox=\([^ ]*\).*/\1/p' "$first_analysis")
color1=$(sed -n 's/^hot_pixels=[0-9]* bbox=[^ ]* mean_hot=\(.*\)$/\1/p' "$first_analysis")
hot2=$(sed -n 's/^hot_pixels=\([0-9]*\).*/\1/p' "$second_analysis")
dominant=$(sed -n 's/^dominant=//p' "$first_analysis")

echo "smoke: frame1 hot=$hot1 bbox=$bbox1 mean=$color1"
echo "smoke: frame2 hot=$hot2 (dominant: $dominant)"

echo "PASS: ignis drew the triangle -- hot=$hot1/$hot2 px bbox=$bbox1 color=$color1, 2 frames on $DISPLAY via $(basename "$LVP_ICD"), ${SECONDS}s"
