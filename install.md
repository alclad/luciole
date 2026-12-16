# install.md — пакеты, установленные в систему для разработки X11-бэкенда

Дата установки: 2026-12-14. Основание: разработка X11-бэкенда Luciole (см. AGENTS.md).
Лог установки: `/tmp/luciole-apt-install.log` (временный, может исчезнуть после перезагрузки).

## Явно запрошенные пакеты (16)

```
meson ninja-build libcurl4-openssl-dev librsvg2-dev libarchive-dev libacl1-dev
libtomlplusplus-dev nlohmann-json3-dev libxcb-randr0-dev libxcb-xfixes0-dev
libxcb-cursor-dev libxcb-shape0-dev libxcb-xkb-dev libxcb-icccm4-dev
libxkbcommon-x11-dev xserver-xephyr xvfb
```

Назначение:
- `meson`, `ninja-build` — система сборки проекта.
- `libcurl4-openssl-dev`, `librsvg2-dev`, `libarchive-dev`, `libacl1-dev`,
  `libtomlplusplus-dev`, `nlohmann-json3-dev` — dev-зависимости самой Luciole
  (без них проект не собирался даже до наших изменений).
- `libxcb-*-dev`, `libxkbcommon-x11-dev` — зависимости нового X11-бэкенда.
- `xserver-xephyr`, `xvfb` — вложенный/виртуальный X-сервер для smoke-тестов под X11.

## Все НОВЫЕ пакеты, поставленные этой командой (37, включая зависимости)

Сверено с /var/log/dpkg.log. libldap2/libldap-common оказались ОБНОВЛЕНИЯМИ,
а не новыми пакетами (см. ниже).

```
comerr-dev
gir1.2-rsvg-2.0
krb5-multidev
libacl1-dev
libarchive-dev
libattr1-dev
libcurl4-openssl-dev
libext2fs-dev
libgssrpc4t64
libjs-highlight.js
libkadm5clnt-mit12
libkadm5srv-mit12
libkdb5-10t64
libkrb5-dev
libldap-dev
liblz4-dev
libnghttp2-dev
libpsl-dev
librsvg2-dev
librtmp-dev
libssh2-1-dev
libtomlplusplus-dev
libxcb-cursor-dev
libxcb-icccm4-dev
libxcb-image0-dev
libxcb-randr0-dev
libxcb-render-util0-dev
libxcb-shape0-dev
libxcb-xfixes0-dev
libxcb-xkb-dev
libxkbcommon-x11-dev
libxxhash-dev
meson
ninja-build
nlohmann-json3-dev
xserver-xephyr
xvfb
```

## Обновлённые пакеты (НЕ новые — откатывать иначе)

```
libldap2         2.6.10+dfsg-1ubuntu5 -> 2.6.13+dfsg-0ubuntu0.26.04.1
libldap-common   2.6.10+dfsg-1ubuntu5 -> 2.6.13+dfsg-0ubuntu0.26.04.1
wayland-protocols 1.47-1 -> 1.49-1ubuntu1~bpo26.04.01  (репозиторий pkg.noctalia.dev resolute-backports;
                 нужен >=1.49 для сборки Luciole; откат: sudo apt install wayland-protocols=1.47-1)
```

## Как удалить

Полное удаление всех новых пакетов с конфигами (включая доп. установки ниже):

```sh
sudo apt purge -y comerr-dev gir1.2-rsvg-2.0 krb5-multidev libacl1-dev libarchive-dev \
  libattr1-dev libcurl4-openssl-dev libext2fs-dev libgssrpc4t64 libjs-highlight.js \
  libkadm5clnt-mit12 libkadm5srv-mit12 libkdb5-10t64 libkrb5-dev \
  libldap-dev liblz4-dev libnghttp2-dev libpsl-dev librsvg2-dev librtmp-dev libssh2-1-dev \
  libtomlplusplus-dev libxcb-cursor-dev libxcb-icccm4-dev libxcb-image0-dev \
  libxcb-randr0-dev libxcb-render-util0-dev libxcb-shape0-dev libxcb-xfixes0-dev \
  libxcb-xkb-dev libxkbcommon-x11-dev libxxhash-dev meson ninja-build nlohmann-json3-dev \
  xserver-xephyr xvfb \
  libstb-dev libstb0t64 libwebp-dev libwebpdecoder3 libsharpyuv-dev libjxl-dev libhwy-dev
sudo apt autoremove --purge -y   # добить осиротевшие зависимости, если остались
```

ВНИМАНИЕ:
- После удаления проект перестанет собираться (нужны хотя бы dev-зависимости Luciole).
- Обновлённые пакеты (libldap2, libldap-common, wayland-protocols) этой командой НЕ удаляются;
  откат wayland-protocols при необходимости: `sudo apt install wayland-protocols=1.47-1`.

## Дополнительные установки (дописывать сюда)

### 2026-12-14, доустановка для сборки baseline

Запрошены: `libstb-dev` (stb-заголовки, требует meson.build), `libwebp-dev`, `libjxl-dev`
(зависимости тестов/кодеков). Новые пакеты с зависимостями (из dpkg.log):

```
libhwy-dev
libjxl-dev
libsharpyuv-dev
libstb0t64
libstb-dev
libwebpdecoder3
libwebp-dev
```

Обновлён: `wayland-protocols` 1.47-1 -> 1.49-1ubuntu1~bpo26.04.01 (см. выше).

### 2026-12-15, установка для сборки AppImage на Debian 13 (trixie)

Запрошены:

```
build-essential meson ninja-build pkg-config libwayland-dev libegl-dev libgles-dev
libfreetype-dev libfontconfig-dev libcairo2-dev libpango1.0-dev libharfbuzz-dev
libxkbcommon-dev libglib2.0-dev libcurl4-openssl-dev libxml2-dev libgdk-pixbuf-2.0-dev
librsvg2-dev libpng-dev libarchive-dev liblzma-dev libacl1-dev libtomlplusplus-dev
nlohmann-json3-dev libstb-dev libxcb-randr0-dev libxcb-xfixes0-dev libxcb-cursor-dev
libxcb-shape0-dev libxcb-xkb-dev libxcb-icccm4-dev libxkbcommon-x11-dev xvfb
```

(`build-essential` уже был установлен; остальные — новые.)
Лог установки: `/tmp/luciole-appimage-apt.log`.

Все НОВЫЕ пакеты, поставленные этой командой (128, включая автоматические зависимости):

```
bzip2-doc comerr-dev gir1.2-freedesktop-dev gir1.2-glib-2.0-dev gir1.2-rsvg-2.0
girepository-tools icu-devtools krb5-multidev libacl1-dev libarchive-dev libattr1-dev
libblkid-dev libbrotli-dev libbz2-dev libcairo2-dev libcurl4-openssl-dev libdatrie-dev
libdav1d-dev libdeflate-dev libegl-dev libext2fs-dev libffi-dev libfontconfig-dev
libfreetype-dev libfribidi-dev libgdk-pixbuf-2.0-dev libgio-2.0-dev libgio-2.0-dev-bin
libgirepository-2.0-0 libgl-dev libgles-dev libgles1 libglib2.0-dev libglib2.0-dev-bin
libglx-dev libgmp-dev libgmpxx4ldbl libgnutls-openssl27t64 libgnutls28-dev libgraphite2-dev
libgssrpc4t64 libharfbuzz-cairo0 libharfbuzz-dev libice-dev libicu-dev libidn2-dev libjbig-dev
libjpeg-dev libjpeg62-turbo-dev libjs-highlight.js libkadm5clnt-mit12 libkadm5srv-mit12
libkdb5-10t64 libkrb5-dev libldap-dev liblerc-dev liblz4-dev liblzma-dev libmount-dev
libnghttp2-dev libnghttp3-dev libp11-kit-dev libpango1.0-dev libpcre2-32-0 libpcre2-dev
libpcre2-posix3 libpixman-1-dev libpkgconf3 libpng-dev libpng-tools libpsl-dev librsvg2-dev
librtmp-dev libselinux1-dev libsepol-dev libsharpyuv-dev libsm-dev libssh2-1-dev libssl-dev
libstb-dev libstb0t64 libsysprof-capture-4-dev libtasn1-6-dev libtasn1-doc libthai-dev
libtiff-dev libtiffxx6 libtomlplusplus-dev libwayland-bin libwayland-dev libwebp-dev
libwebpdecoder3 libx11-dev libxau-dev libxcb-cursor-dev libxcb-icccm4-dev libxcb-image0-dev
libxcb-randr0-dev libxcb-render-util0-dev libxcb-render0-dev libxcb-shape0-dev libxcb-shm0-dev
libxcb-xfixes0-dev libxcb-xkb-dev libxcb1-dev libxdmcp-dev libxext-dev libxft-dev
libxkbcommon-dev libxkbcommon-x11-dev libxml2-dev libxrender-dev libxxhash-dev libzstd-dev
meson native-architecture nettle-dev ninja-build nlohmann-json3-dev pango1.0-tools pkg-config
pkgconf pkgconf-bin uuid-dev x11proto-dev xorg-sgml-doctools xtrans-dev xvfb
```

Дополнительно вручную установлен **wayland-protocols 1.49** (в Debian 13 штатно только
1.44, а проекту нужен >=1.49; `wayland-scanner` в Debian 1.23 не может собрать
wayland-protocols 1.49 из-за атрибута `frozen` в новых XML, поэтому XML-файлы и
`wayland-protocols.pc` скопированы из tar-архива 1.49 без сборки):

- `/usr/local/share/wayland-protocols/{stable,staging,unstable,experimental}/`
- `/usr/local/include/wayland-protocols/`
- `/usr/local/lib/pkgconfig/wayland-protocols.pc`

Удаление всего установленного для AppImage:

```sh
sudo apt purge -y \
  bzip2-doc comerr-dev gir1.2-freedesktop-dev gir1.2-glib-2.0-dev gir1.2-rsvg-2.0 \
  girepository-tools icu-devtools krb5-multidev libacl1-dev libarchive-dev libattr1-dev \
  libblkid-dev libbrotli-dev libbz2-dev libcairo2-dev libcurl4-openssl-dev libdatrie-dev \
  libdav1d-dev libdeflate-dev libegl-dev libext2fs-dev libffi-dev libfontconfig-dev \
  libfreetype-dev libfribidi-dev libgdk-pixbuf-2.0-dev libgio-2.0-dev libgio-2.0-dev-bin \
  libgirepository-2.0-0 libgl-dev libgles-dev libgles1 libglib2.0-dev libglib2.0-dev-bin \
  libglx-dev libgmp-dev libgmpxx4ldbl libgnutls-openssl27t64 libgnutls28-dev \
  libgraphite2-dev libgssrpc4t64 libharfbuzz-cairo0 libharfbuzz-dev libice-dev libicu-dev \
  libidn2-dev libjbig-dev libjpeg-dev libjpeg62-turbo-dev libjs-highlight.js \
  libkadm5clnt-mit12 libkadm5srv-mit12 libkdb5-10t64 libkrb5-dev libldap-dev liblerc-dev \
  liblz4-dev liblzma-dev libmount-dev libnghttp2-dev libnghttp3-dev libp11-kit-dev \
  libpango1.0-dev libpcre2-32-0 libpcre2-dev libpcre2-posix3 libpixman-1-dev libpkgconf3 \
  libpng-dev libpng-tools libpsl-dev librsvg2-dev librtmp-dev libselinux1-dev libsepol-dev \
  libsharpyuv-dev libsm-dev libssh2-1-dev libssl-dev libstb-dev libstb0t64 \
  libsysprof-capture-4-dev libtasn1-6-dev libtasn1-doc libthai-dev libtiff-dev libtiffxx6 \
  libtomlplusplus-dev libwayland-bin libwayland-dev libwebp-dev libwebpdecoder3 libx11-dev \
  libxau-dev libxcb-cursor-dev libxcb-icccm4-dev libxcb-image0-dev libxcb-randr0-dev \
  libxcb-render-util0-dev libxcb-render0-dev libxcb-shape0-dev libxcb-shm0-dev \
  libxcb-xfixes0-dev libxcb-xkb-dev libxcb1-dev libxdmcp-dev libxext-dev libxft-dev \
  libxkbcommon-dev libxkbcommon-x11-dev libxml2-dev libxrender-dev libxxhash-dev \
  libzstd-dev meson native-architecture nettle-dev ninja-build nlohmann-json3-dev \
  pango1.0-tools pkg-config pkgconf pkgconf-bin uuid-dev x11proto-dev xorg-sgml-doctools \
  xtrans-dev xvfb
sudo apt autoremove --purge -y
sudo rm -rf /usr/local/share/wayland-protocols /usr/local/include/wayland-protocols \
  /usr/local/lib/pkgconfig/wayland-protocols.pc
```

(`appimagetool` скачан только в `/tmp` и в систему не устанавливался.)

### 2026-12-16, доустановка для проверки X11-фолбэка и тестов (Debian 13)

Запрошены:

```
openbox webp-pixbuf-loader ffmpeg libjxl-gdk-pixbuf libavif-gdk-pixbuf heif-gdk-pixbuf
```

Назначение: `openbox` — регресс-тест X11-ветки с реальным WM (EWMH);
`ffmpeg` + gdk-pixbuf-загрузчики WebP/JPEG XL/AVIF/HEIF — зависимости headless-тестов
`preview-metadata` и `thumbnail` (без них они падали на отсутствии `ffmpeg` и лоадеров).

Новые пакеты (13, включая зависимости):

```
ffmpeg libavdevice61 webp-pixbuf-loader
libid3tag0 libimlib2t64 libobrender32v5 libobt2v5 obconf openbox scrot
heif-gdk-pixbuf libavif-gdk-pixbuf libjxl-gdk-pixbuf
```

Обновлены (НЕ новые): `libheif1` и плагины `libheif-plugin-libde265/x265/aomenc/j2kdec/dav1d`
(amd64/i386, 11 пакетов) `1.23.6-2~deb13u1 -> 1.23.7-2~deb13u1` (пришли с `heif-gdk-pixbuf`).

Удаление этих пакетов:

```sh
sudo apt purge -y ffmpeg libavdevice61 webp-pixbuf-loader libid3tag0 libimlib2t64 \
  libobrender32v5 libobt2v5 obconf openbox scrot heif-gdk-pixbuf \
  libavif-gdk-pixbuf libjxl-gdk-pixbuf
sudo apt autoremove --purge -y
```

### 2026-12-16, weston для Wayland-smoke (Debian 13)

Запрошен: `weston` (headless Wayland-композитор для проверки Wayland-пути без Wayland-сессии).
Новые пакеты (7): `weston libweston-14-0 libseat1 libneatvnc0 libaml0t64 libturbojpeg0 libfreerdp-server3-3`.

Удаление:

```sh
sudo apt purge -y weston libweston-14-0 libseat1 libneatvnc0 libaml0t64 libturbojpeg0 libfreerdp-server3-3
sudo apt autoremove --purge -y
```
