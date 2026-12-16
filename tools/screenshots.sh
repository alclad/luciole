#!/usr/bin/env bash
# Regenerate the user-guide screenshots in docs/user/assets/.
#
# Usage: tools/screenshots.sh [luciole-binary]
#
# Runs the binary inside a nested Umbriel session with a throwaway home, config
# and D-Bus session, so nothing of the user's desktop or settings is touched.
# Shots use the Ayu dark palette (tools/screenshots/ayu-dark.json), rendered into
# luciole's colors.toml by `noctalia theme`, so they stand out from the docs site's
# own Noctalia palette. Needs: noctalia, umbriel, grim, wtype, wlrctl, magick, cwebp,
# and a running Wayland session to nest in. ICON_THEME overrides Rose-Pine-Plus-Dark.
# Timing based: raise PAUSE if a shot comes out half drawn.
#
# SHOTS_BACKEND=x11 runs the same fixture inside a throwaway Xvfb display with
# openbox (when available) instead of the nested Wayland compositor. It needs
# Xvfb, xdotool, import and magick (cwebp is used when present, otherwise magick
# writes WebP) and works from a plain X11 session or headless. SHOTS_OUT overrides
# the output directory (default docs/user/assets).
set -euo pipefail

bin=${1:-build-debug/luciole}
PAUSE=${PAUSE:-2}
# Window corner radius in output pixels.
RADIUS=${RADIUS:-7}

if [[ ${SHOTS_INNER:-} ]]; then
  backend=${SHOTS_BACKEND:-wayland}
  if [[ $backend == x11 ]]; then
    app_pid=""
    stop_app() {
      [[ -n ${app_pid:-} ]] || return 0
      kill "$app_pid" 2>/dev/null || true
      (sleep 3; kill -9 "$app_pid" 2>/dev/null || true) &
      local watchdog=$!
      wait "$app_pid" 2>/dev/null || true
      kill "$watchdog" 2>/dev/null || true
      wait "$watchdog" 2>/dev/null || true
      app_pid=""
    }
    trap stop_app EXIT
    key_down() { xdotool key --clearmodifiers --delay 80 Down; }
    ctrl_combo() { xdotool key --clearmodifiers "ctrl+$1"; }
    key_escape() { xdotool key --clearmodifiers Escape; }
    key_f3() {
      # Under Xvfb's multi-group keymap xdotool prepends Alt_L when asked for a
      # function keysym by name; send the raw X keycode instead.
      local code
      code=$(xmodmap -pk 2>/dev/null | awk '$0 ~ /[(]F3[)]/ {print $1; exit}') || true
      xdotool key --clearmodifiers "${code:-69}"
    }
    shot() { # name; crop to the window geometry and round the corners
      local try wid width height x y
      for try in 1 2 3 4 5; do
        sleep "$PAUSE"
        wid=$(xdotool search --onlyvisible --class luciole 2>/dev/null | head -1 || true)
        if [[ -n $wid ]]; then
          eval "$(xdotool getwindowgeometry --shell "$wid")"
          width=${WIDTH:-0}
          height=${HEIGHT:-0}
          x=${X:-0}
          y=${Y:-0}
          [[ $width -gt 300 ]] && break # a window that is still opening reports a tiny size
        fi
        [[ $try -lt 5 ]] || { echo "$1: no window found, raise PAUSE" >&2; touch "$SHOTS_TMP/failed"; exit 1; }
      done
      # Capture the root window so dialogs/popups (separate override-redirect X11
      # windows) appear over the main window, then crop to the main window.
      import -window root "$SHOTS_TMP/raw.png"
      magick "$SHOTS_TMP/raw.png" -crop "${width}x${height}+${x}+${y}" +repage -alpha set \
        \( +clone -channel A -evaluate set 0 +channel -fill white \
        -draw "roundrectangle 0,0 $((width - 1)),$((height - 1)) $RADIUS,$RADIUS" \) \
        -compose DstIn -composite "$SHOTS_TMP/$1.png"
      if command -v cwebp >/dev/null 2>&1; then
        cwebp -quiet -lossless -z 9 "$SHOTS_TMP/$1.png" -o "$SHOTS_OUT/$1.webp"
      else
        magick "$SHOTS_TMP/$1.png" -define webp:lossless=true "$SHOTS_OUT/$1.webp"
      fi
      echo "wrote $SHOTS_OUT/$1.webp"
    }
    start() { # folder
      stop_app
      sleep 1 # let the previous instance release its D-Bus name
      "$SHOTS_BIN" "$1" >>"$SHOTS_TMP/app.log" 2>&1 &
      app_pid=$!
      for _ in $(seq 50); do
        xdotool search --onlyvisible --class luciole >/dev/null 2>&1 && break
        sleep 0.2
      done
      sleep "$PAUSE"
    }
  else
    # Inside the nested compositor: WAYLAND_DISPLAY is the nested socket.
    # shellcheck disable=SC2329
    press() { wtype -d 80 "$@"; }
    key_down() { press -k Down; }
    ctrl_combo() { press -M ctrl -k "$1" -m ctrl; }
    key_escape() { press -k Escape; }
    key_f3() { press -k F3; }
    shot() { # name; crop to the window's geometry (global layout) on the capture output
      local try geom size x y outx
      for try in 1 2 3 4 5; do
        sleep "$PAUSE"
        geom=$(umbriel windows | grep -o '[0-9]*x[0-9]*+[0-9]*+[0-9]*' | head -1)
        [[ ${geom%%x*} -gt 300 ]] 2>/dev/null && break # a window that is still opening reports a tiny size
        [[ $try -lt 5 ]] || { echo "$1: no window found, raise PAUSE" >&2; touch "$SHOTS_TMP/failed"; exit 1; }
      done
      outx=$(umbriel outputs | awk '/^shots/ {f = 1} f && /Position:/ {split($2, a, ","); print a[1]; exit}')
      size=${geom%%+*}
      IFS=+ read -r _ x y <<<"$geom"
      grim -o shots "$SHOTS_TMP/raw.png"
      # Round the corners with transparency so the nested wallpaper does not show behind them.
      magick "$SHOTS_TMP/raw.png" -crop "$size+$((x - outx))+$y" +repage -alpha set \
        \( +clone -channel A -evaluate set 0 +channel -fill white \
        -draw "roundrectangle 0,0 $((${size%%x*} - 1)),$((${size##*x} - 1)) $RADIUS,$RADIUS" \) \
        -compose DstIn -composite "$SHOTS_TMP/$1.png"
      cwebp -quiet -lossless -z 9 "$SHOTS_TMP/$1.png" -o "$SHOTS_OUT/$1.webp"
      echo "wrote $SHOTS_OUT/$1.webp"
    }
    start() { # folder
      pkill -x luciole 2>/dev/null || true
      sleep 1 # let the previous instance release its D-Bus name
      "$SHOTS_BIN" "$1" &
      for _ in $(seq 50); do
        umbriel windows | grep -q . && break
        sleep 0.2
      done
      sleep "$PAUSE"
    }

    # A fixed-size virtual output makes every shot the same size; windows open on the focused output.
    umbriel output-create shots "${OUTPUT:-1280x800@60}"
    sleep 1 # the new output must exist before it can take focus
    umbriel msg output-focus-right
    trap 'pkill -x luciole; kill "$PPID"' EXIT # always end the nested compositor, even on failure
  fi
  pictures=$HOME/Pictures

  start "$pictures"
  for _ in 1 2 3 4; do key_down; done
  ctrl_combo 1
  shot views-grid
  shot index-hero
  ctrl_combo 2
  shot views-list
  ctrl_combo 3
  shot views-columns

  start "$HOME"
  ctrl_combo 2
  shot getting-started-window

  start "$pictures"
  ctrl_combo 2
  key_f3
  shot tabs-split-view

  start "$pictures"
  key_down
  key_down
  shot preview-side

  start "$HOME"
  key_escape # dismiss the tooltip under the resting pointer
  shot sidebar-places

  start "$HOME"
  ctrl_combo comma
  shot settings

  exit 0
fi

root=$(cd "$(dirname "$0")/.." && pwd)
out=${SHOTS_OUT:-$root/docs/user/assets}
bin=$(realpath "$bin")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$out" "$tmp"/{home,config/luciole,cache,data,state,run}
chmod 700 "$tmp/run"
home=$tmp/home

# Fixture: public-domain paintings (see tools/screenshots/pictures/README.md), a few folders and files.
mkdir -p "$home"/{Desktop,Documents,Downloads,Music,Videos,Pictures/Holidays,Projects/{website,notes},Reports}
cp "$root"/tools/screenshots/pictures/*.jpg "$home/Pictures/"
for f in Documents/notes.txt Documents/budget.csv Downloads/archive.zip; do echo "$f" >"$home/$f"; done
cat >"$tmp/config/user-dirs.dirs" <<EOF
XDG_DESKTOP_DIR="\$HOME/Desktop"
XDG_DOCUMENTS_DIR="\$HOME/Documents"
XDG_DOWNLOAD_DIR="\$HOME/Downloads"
XDG_MUSIC_DIR="\$HOME/Music"
XDG_PICTURES_DIR="\$HOME/Pictures"
XDG_VIDEOS_DIR="\$HOME/Videos"
EOF
mkdir -p "$tmp/config/gtk-3.0"
printf 'file://%s/Projects Projects\nfile://%s/Reports Reports\n' "$home" "$home" >"$tmp/config/gtk-3.0/bookmarks"
printf '[browser]\nview_mode = "grid"\n' >"$tmp/config/luciole/config.toml"

# Render luciole/colors.toml from the Ayu dark palette into the throwaway config.
HOME=$home XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data" XDG_STATE_HOME="$tmp/state" \
  XDG_CACHE_HOME="$tmp/cache" noctalia theme --theme-json "$root/tools/screenshots/ayu-dark.json" \
  --builtin-config --default-mode dark >/dev/null 2>&1
[[ -f $tmp/config/luciole/colors.toml ]] || { echo "noctalia theme did not write luciole/colors.toml" >&2; exit 1; }

# The icon theme comes from the desktop settings (GSettings, here a plain key file); the theme
# itself is found through the real data dir.
real_data=${XDG_DATA_HOME:-$HOME/.local/share}
icons=${ICON_THEME:-Rose-Pine-Plus-Dark}
if [[ -d $real_data/icons/$icons || -d /usr/share/icons/$icons ]]; then
  mkdir -p "$tmp/config/glib-2.0/settings"
  printf "[org/gnome/desktop/interface]\nicon-theme='%s'\ncolor-scheme='prefer-dark'\n" "$icons" >"$tmp/config/glib-2.0/settings/keyfile"
fi

if [[ ${SHOTS_BACKEND:-wayland} == x11 ]]; then
  for tool in Xvfb xdotool import magick; do
    command -v "$tool" >/dev/null 2>&1 || { echo "SHOTS_BACKEND=x11 needs $tool" >&2; exit 1; }
  done
  display_file=$tmp/display
  Xvfb -screen 0 "${X11_SCREEN:-1280x800x24}" -nolisten tcp -displayfd 3 3>"$display_file" >/dev/null 2>&1 &
  xvfb_pid=$!
  wm_pid=""
  cleanup_x11() {
    [[ -n ${wm_pid:-} ]] && kill "$wm_pid" 2>/dev/null || true
    kill "$xvfb_pid" 2>/dev/null || true
    rm -rf "$tmp"
  }
  trap cleanup_x11 EXIT
  for _ in $(seq 50); do [[ -s $display_file ]] && break; sleep 0.1; done
  [[ -s $display_file ]] || { echo "Xvfb failed to start" >&2; exit 1; }
  display=":$(cat "$display_file")"
  if command -v openbox >/dev/null 2>&1; then
    DISPLAY="$display" openbox >/dev/null 2>&1 &
    wm_pid=$!
    sleep 0.8
  fi
  env -i PATH="$PATH" DISPLAY="$display" LUCIOLE_BACKEND=x11 LIBGL_ALWAYS_SOFTWARE=1 HOME="$home" \
    XDG_CONFIG_HOME="$tmp/config" XDG_CACHE_HOME="$tmp/cache" XDG_DATA_HOME="$tmp/data" \
    XDG_STATE_HOME="$tmp/state" XDG_RUNTIME_DIR="$tmp/run" \
    XDG_DATA_DIRS="$real_data:/usr/local/share:/usr/share" GSETTINGS_BACKEND=keyfile GVFS_DISABLE_FUSE=1 \
    SHOTS_INNER=1 SHOTS_BACKEND=x11 SHOTS_TMP="$tmp" SHOTS_OUT="$out" SHOTS_BIN="$bin" \
    PAUSE="$PAUSE" RADIUS="$RADIUS" \
    dbus-run-session -- bash "$0" || true
else
  printf '[general]\nshow_cheatsheet = false\n' >"$tmp/umbriel.toml"

  parent=${WAYLAND_DISPLAY:?run inside a Wayland session}
  [[ $parent == /* ]] || parent=${XDG_RUNTIME_DIR:?}/$parent

  env -i PATH="$PATH" WAYLAND_DISPLAY="$parent" HOME="$home" \
    XDG_CONFIG_HOME="$tmp/config" XDG_CACHE_HOME="$tmp/cache" XDG_DATA_HOME="$tmp/data" \
    XDG_STATE_HOME="$tmp/state" XDG_RUNTIME_DIR="$tmp/run" \
    XDG_DATA_DIRS="$real_data:/usr/local/share:/usr/share" GSETTINGS_BACKEND=keyfile GVFS_DISABLE_FUSE=1 \
    SHOTS_INNER=1 SHOTS_BACKEND=wayland SHOTS_TMP="$tmp" SHOTS_OUT="$out" SHOTS_BIN="$bin" \
    PAUSE="$PAUSE" RADIUS="$RADIUS" \
    dbus-run-session -- bash -c '
      umbriel -c "'"$tmp"'/umbriel.toml" -s "'"$0"'"
    ' || true # killed by the driver on exit, so its status says nothing
fi
# The nested compositor/X11 driver exit status does not carry the inner script's, so check the marker.
[[ ! -e $tmp/failed ]]
