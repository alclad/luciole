# Building from source

Build Luciole yourself when no package exists for your distribution or when you want to develop it.

Luciole builds with `just`, Meson and a C++23 compiler (GCC 13+ or Clang 16+).

## Install the dependencies

### Arch Linux

Build and library dependencies:

```sh
sudo pacman -S --needed base-devel meson just \
  wayland wayland-protocols libglvnd \
  glib2 freetype2 fontconfig cairo pango harfbuzz libxkbcommon \
  gdk-pixbuf2 librsvg libpng libarchive xz acl \
  tomlplusplus nlohmann-json stb
```

Runtime services and optional helpers:

```sh
sudo pacman -S --needed shared-mime-info glycin gsettings-desktop-schemas dconf \
  adwaita-icon-theme gvfs gvfs-smb gvfs-dnssd glib-networking \
  ffmpeg ffmpegthumbnailer poppler 7zip xdg-terminal-exec
```

GVfs provides Trash and network locations. The other helpers enable media and PDF thumbnails, encrypted 7z archives and terminal actions; see [optional features](installation.md#optional-features).

### Fedora

Build and library dependencies:

```sh
sudo dnf install gcc-c++ meson just \
  wayland-devel wayland-protocols-devel libglvnd-devel \
  glib2-devel freetype-devel fontconfig-devel cairo-devel pango-devel harfbuzz-devel libxkbcommon-devel \
  gdk-pixbuf2-devel librsvg2-devel libpng-devel libarchive-devel xz-devel libacl-devel \
  tomlplusplus-devel json-devel stb_image_resize2-devel
```

Runtime services and optional helpers:

```sh
sudo dnf install shared-mime-info glycin-loaders gsettings-desktop-schemas dconf \
  adwaita-icon-theme gvfs gvfs-smb glib-networking \
  ffmpeg-free ffmpegthumbnailer poppler-utils 7zip xdg-terminal-exec
```

Fedora's `ffmpeg-free` omits some patent-encumbered codecs. The `ffmpeg` package from [RPM Fusion](https://rpmfusion.org/) gives thumbnails for more video formats.

### Other distributions

Install the development packages listed in [PACKAGING.md](../../PACKAGING.md#dependencies).

## Build and install

```sh
git clone https://github.com/noctalia-dev/luciole.git
cd luciole
just build release
sudo just install release
```

This installs under `/usr/local`. Run `just configure release /usr` before building to choose another prefix. To uninstall, run `sudo ninja -C build-release uninstall` from the same checkout.

### X11 backend

Luciole runs on Wayland or X11. The backend is auto-selected at runtime (`WAYLAND_DISPLAY` → Wayland, otherwise `DISPLAY` → X11); force it with `luciole --backend=x11` or `LUCIOLE_BACKEND=x11`. X11 support is compiled when the `x11` meson feature finds the xcb libraries (`xcb`, `xcb-randr`, `xcb-xfixes`, `xcb-cursor`, `xcb-shape`, `xcb-xkb`, `xcb-icccm`, `xkbcommon-x11`); it is `auto` by default. To build a Wayland-only binary without those packages, configure with `-Dx11=disabled` (e.g. `meson setup build-release -Dx11=disabled`). On Debian/Ubuntu the X11 development packages are `libxcb-randr0-dev libxcb-xfixes0-dev libxcb-cursor-dev libxcb-shape0-dev libxcb-xkb-dev libxcb-icccm4-dev libxkbcommon-x11-dev`.

## Development builds

Inside the source directory, `just run release` builds and starts Luciole with the source tree's assets, without installing. Do not reuse that asset override in an installed launcher.

Run `just` to list every recipe. [CONTRIBUTING.md](../../CONTRIBUTING.md) covers checks and code style.
