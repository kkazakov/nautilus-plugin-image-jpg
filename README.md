# nautilus-plugin-image-jpg

A tiny native GNOME Files (Nautilus) extension that adds **Convert to JPEG** to the right-click menu of image files. It converts each selected non-JPEG image and saves a JPEG copy next to the original as `<filename>.jpg`. If that name already exists, it uses `<filename>-1.jpg`, then `<filename>-2.jpg`, and so on, never overwriting anything.

- `holiday.png` → `holiday.jpg`
- `holiday.png` converted again → `holiday-1.jpg`
- `scan.WEBP` → `scan.jpg`
- `diagram.multi.part.tiff` → `diagram.multi.part.jpg`
- `.hidden.png` → `.hidden.jpg`
- `holiday.jpg` → no action (already JPEG)

The extension is written in C against the Nautilus extension API and GdkPixbuf, with no Python runtime, shell helper, or external image converter.

## Quick start

Release [v1.0.0](https://github.com/kkazakov/nautilus-plugin-image-jpg/releases/tag/v1.0.0) ships prebuilt packages for x86-64 systems:

- **Debian / Ubuntu (amd64):** download `nautilus-plugin-image-jpg_1.0.0-1_amd64.deb`, then run `sudo apt install ./nautilus-plugin-image-jpg_1.0.0-1_amd64.deb`.
- **Arch Linux (x86_64):** download `nautilus-plugin-image-jpg-1.0.0-1-x86_64.pkg.tar.zst`, then run `sudo pacman -U ./nautilus-plugin-image-jpg-1.0.0-1-x86_64.pkg.tar.zst`.
- **From source:** run `make && make test && sudo make install` in a clone of this repository.

Download the files from [Releases](https://github.com/kkazakov/nautilus-plugin-image-jpg/releases/tag/v1.0.0), or use the checksum-verified `curl` commands under [Installation](#installation). After installing, run `nautilus -q`, reopen Files, right-click an image, and choose **Convert to JPEG**. The new `.jpg` file appears in the same folder.

## Features

- Top-level **Convert to JPEG** item in the Files context menu.
- Works on one image or a multi-file selection of supported non-JPEG images.
- Accepts any image format GdkPixbuf can read, except JPEG: PNG, WebP, BMP, TIFF, ICO, AVIF, GIF, SVG, HEIC/HEIF, JPEG XL, QOI, TGA, OpenEXR, camera RAW, and more depending on installed loaders.
- Runs conversion on a worker thread so the Files window stays responsive.
- Reports results and failures through desktop notifications from the running Files application.
- Never modifies the original image.
- Never overwrites existing files: chooses `<filename>.jpg`, then `<filename>-1.jpg`, `<filename>-2.jpg`, and so on, using the first free name.
- Writes atomically through a hidden temporary file, so a failed conversion cannot leave a partial output or disturb an existing file.
- Flattens transparency onto a white background, since JPEG has no alpha channel.
- Bakes EXIF/TIFF orientation into pixels before saving, so rotated photos stay upright.
- Preserves file permissions: a new output copies the source file's mode.
- Handles Unicode filenames, hidden filenames such as `.photo.png`, uppercase extensions, and names with multiple dots.
- Available as Debian/Ubuntu `.deb` and Arch Linux `.pkg.tar.zst` release packages, or built directly from source.

## How it works

| Selection | Result |
| --- | --- |
| Supported local non-JPEG image | **Convert to JPEG** is shown. |
| Several supported local non-JPEG images | One **Convert to JPEG** action converts all of them. |
| Empty selection, directory, non-image, remote file, JPEG file, or unsupported image format | The action is hidden. |
| Mix of supported and unsupported/JPEG files | The action is hidden so no file in the selection is silently skipped. |
| Supported extension, but corrupt/unreadable source or unwritable folder | Action is shown; clicking it produces an error notification and no partial output file. |

### Output naming

The output is always written beside the source file. The original filename up to its last dot is kept and `.jpg` is appended. The extension is always lowercase `.jpg`, regardless of the source extension's case. Existing files are never replaced.

| Original source | Files already present | Output |
| --- | --- | --- |
| `photo.png` | none | `photo.jpg` |
| `photo.png` | `photo.jpg` | `photo-1.jpg` |
| `photo.png` | `photo.jpg`, `photo-1.jpg` | `photo-2.jpg` |
| `photo.png` | `photo.jpg`, `photo-2.jpg` | `photo-1.jpg` (first free name) |
| `scan.WEBP` | none | `scan.jpg` |
| `archive.2026.tiff` | none | `archive.2026.jpg` |
| `.hidden.png` | none | `.hidden.jpg` |
| `photo.jpg.png` | none | `photo.jpg.jpg` |
| `no-extension` | — | No action; the source filename must have an extension |
| `photo.jpg` | — | No action; already a JPEG |

If a candidate name such as `photo.jpg` or `photo-1.jpg` is already occupied by any filesystem entry, including a directory, it is skipped and the next suffix is tried. Re-running a conversion on the same source is therefore non-destructive and predictable: `photo.jpg`, `photo-1.jpg`, `photo-2.jpg`, and so on.

The converted JPEG is encoded into a hidden temporary file (`.image-jpg-XXXXXX`) in the target directory, chmodded to the source file's mode, and then published under the first free name with an atomic hard link (falling back to an exclusive-create reservation on filesystems without hard links). On any error, the temporary file is removed and every existing output is left untouched. Concurrent conversions of the same image cannot overwrite each other because name selection and publication are atomic.

### What "JPEG" means

The output is a standard JPEG written by GdkPixbuf's JPEG saver at quality 92. JPEG has no alpha channel, so any source transparency is flattened onto a white background before encoding: fully transparent pixels become white, and partially transparent pixels are blended over white.

Metadata such as EXIF, XMP, IPTC, and ICC profiles is not copied to the output. EXIF/TIFF orientation is applied to pixels first; other metadata is dropped.

The source image is decoded by content, not by its extension. A file with a non-JPEG extension that actually contains JPEG data is rejected as already JPEG; a PNG saved with a `.bmp` extension still converts to JPEG pixels.

## Supported formats

The extension asks GdkPixbuf at runtime which formats are enabled, then matches the source filename extension against their extension lists. Because the output is always JPEG, the source format only needs to be readable by GdkPixbuf; it does not need a writable saver. JPEG (`jpg`, `jpeg`, `jpe`) is explicitly excluded, and the output format must be writable by GdkPixbuf (standard JPEG saver). In the tested environment this includes:

| Format | Extensions | Notes |
| --- | --- | --- |
| PNG | `.png` | Lossless; alpha flattened onto white. Covered by tests. |
| WebP | `.webp` | Readable via WebP loader; alpha flattened onto white. Covered by tests. |
| BMP | `.bmp` | Covered by tests. |
| TIFF | `.tif`, `.tiff` | EXIF/TIFF orientation applied; covered by tests. |
| ICO | `.ico`, `.cur` | Covered by tests. |
| AVIF | `.avif` | Requires an AVIF-capable GdkPixbuf loader. Covered by tests. |
| GIF | `.gif` | Readable format without a writable saver; converted to single-frame JPEG. |
| SVG | `.svg`, `.svgz` | Converted when an SVG GdkPixbuf loader is installed. |
| HEIC/HEIF, JPEG XL, QOI, TGA, OpenEXR, PNM/PBM/PGM/PPM, XBM, XPM, DDS, ICNS, camera RAW | various | Converted when a readable GdkPixbuf loader is installed. |

What GdkPixbuf exposes depends on installed packages and loaders. Image types without an installed readable GdkPixbuf loader are hidden from the menu. Adding a readable GdkPixbuf loader for one of them makes it eligible automatically, even if GdkPixbuf cannot write that format.

Other limits:

- Local files only. Remote GVFS locations such as `smb://`, `sftp://`, or `dav://` do not expose a local path and are hidden.
- JPEG inputs are hidden, both by extension and when Nautilus reports MIME type `image/jpeg`.
- Files without a filename extension are hidden, even if their content is an image.
- Animated inputs produce a single-frame JPEG (the frame loaded by GdkPixbuf).
- Files on read-only directories can still be selected, but conversion fails with a notification.
- Formats whose loader needs extra parameters (for example raw pixel dumps) are listed by GdkPixbuf but fail conversion with a readable error notification.

## Requirements

### Runtime

- GNOME Files (Nautilus) 43 or newer with Nautilus extension API 4 (`libnautilus-extension-4`). Tested with Nautilus 51.2.
- GdkPixbuf 2 and GIO/GLib. Tested with GdkPixbuf 2.44.8 and GLib 2.90.2.
- Release packages pull in these libraries automatically through `apt` or `pacman`.

### Build from source

- A C compiler, GNU Make, and `pkg-config`.
- Nautilus extension API 4 headers and GdkPixbuf 2 headers, as listed below.

### Build dependencies by distribution

**Arch Linux, CachyOS, Manjaro:**

```sh
sudo pacman -S --needed base-devel pkgconf libnautilus-extension gdk-pixbuf2
```

**Debian, Ubuntu, Linux Mint, Pop!\_OS:**

```sh
sudo apt update
sudo apt install build-essential pkg-config libnautilus-extension-dev libgdk-pixbuf-2.0-dev
```

**Fedora:**

```sh
sudo dnf install gcc make pkgconf-pkg-config nautilus-devel gdk-pixbuf2-devel
```

On other distributions, install equivalents of those packages. The build needs the `libnautilus-extension-4` pkg-config module and the GdkPixbuf and GIO pkg-config modules, plus headers and linker libraries. Confirm before building:

```sh
pkg-config --modversion libnautilus-extension-4
pkg-config --variable=extensiondir libnautilus-extension-4
```

## Installation

Every installation method places the same module, `libnautilus-image-jpg.so`, in Nautilus's compiled-in extension directory: `/usr/lib/nautilus/extensions-4` on Arch and `/usr/lib/x86_64-linux-gnu/nautilus/extensions-4` on Debian/Ubuntu. Choose **one** method. After installing, restart Files with `nautilus -q` and reopen it.

### Option 1: Install the Debian / Ubuntu package

Release asset: [`nautilus-plugin-image-jpg_1.0.0-1_amd64.deb`](https://github.com/kkazakov/nautilus-plugin-image-jpg/releases/download/v1.0.0/nautilus-plugin-image-jpg_1.0.0-1_amd64.deb)

- **Architecture:** `amd64` / x86-64.
- **Built on:** clean Debian 12 (bookworm), so it runs on Debian 12+ and Ubuntu 24.04+ (both ship Nautilus 43 or newer). Ubuntu 22.04 ships Nautilus 42 and is not supported by this binary package; use a newer release or build from source on a system with Nautilus 43+.
- **Dependencies:** `nautilus (>= 43~)`, `libnautilus-extension4 (>= 43~)`, `libgdk-pixbuf-2.0-0`, `libglib2.0-0`, and `libc6`, resolved by `apt`.
- **Installed files:** the extension module, `/usr/share/doc/nautilus-plugin-image-jpg/README.md.gz`, `changelog.Debian.gz`, and `copyright`.

```sh
mkdir -p ~/Downloads/nautilus-plugin-image-jpg
cd ~/Downloads/nautilus-plugin-image-jpg
curl -fLO https://github.com/kkazakov/nautilus-plugin-image-jpg/releases/download/v1.0.0/nautilus-plugin-image-jpg_1.0.0-1_amd64.deb
curl -fLO https://github.com/kkazakov/nautilus-plugin-image-jpg/releases/download/v1.0.0/SHA256SUMS
sha256sum -c SHA256SUMS --ignore-missing
sudo apt install ./nautilus-plugin-image-jpg_1.0.0-1_amd64.deb
nautilus -q
```

If your `apt` version does not accept a local `.deb` path, use `sudo dpkg -i ./nautilus-plugin-image-jpg_1.0.0-1_amd64.deb` followed by `sudo apt-get install -f` to resolve dependencies.

Uninstall:

```sh
sudo apt remove nautilus-plugin-image-jpg
nautilus -q
```

### Option 2: Install the Arch Linux package

Release asset: [`nautilus-plugin-image-jpg-1.0.0-1-x86_64.pkg.tar.zst`](https://github.com/kkazakov/nautilus-plugin-image-jpg/releases/download/v1.0.0/nautilus-plugin-image-jpg-1.0.0-1-x86_64.pkg.tar.zst)

- **Architecture:** `x86_64`.
- **Built on:** clean official Arch Linux (`base-devel`) with generic x86-64 flags, not CachyOS/znver4-optimized binaries.
- **Dependencies:** `nautilus>=43` and `gdk-pixbuf2`, resolved by `pacman`.
- **Installed files:** `/usr/lib/nautilus/extensions-4/libnautilus-image-jpg.so` and `/usr/share/licenses/nautilus-plugin-image-jpg/LICENSE`.

```sh
mkdir -p ~/Downloads/nautilus-plugin-image-jpg
cd ~/Downloads/nautilus-plugin-image-jpg
curl -fLO https://github.com/kkazakov/nautilus-plugin-image-jpg/releases/download/v1.0.0/nautilus-plugin-image-jpg-1.0.0-1-x86_64.pkg.tar.zst
curl -fLO https://github.com/kkazakov/nautilus-plugin-image-jpg/releases/download/v1.0.0/SHA256SUMS
sha256sum -c SHA256SUMS --ignore-missing
sudo pacman -U ./nautilus-plugin-image-jpg-1.0.0-1-x86_64.pkg.tar.zst
nautilus -q
```

You can also build the package from the included [`PKGBUILD`](packaging/arch/PKGBUILD):

```sh
cd packaging/arch
makepkg -si
```

`makepkg` requires `base-devel` and network access to fetch the `v1.0.0` git tag; its `check()` step runs `make test` before packaging.

Uninstall:

```sh
sudo pacman -R nautilus-plugin-image-jpg
nautilus -q
```

### Option 3: Build and install from source

On systems with the [build dependencies](#build-dependencies-by-distribution), clone the repository and build:

```sh
git clone https://github.com/kkazakov/nautilus-plugin-image-jpg.git
cd nautilus-plugin-image-jpg
make
make test
```

`make` produces `build/libnautilus-image-jpg.so`; `make test` builds and runs the engine and extension tests. Install the module into Nautilus's extension directory:

```sh
sudo make install
```

The install target copies the module to the directory reported by `pkg-config --variable=extensiondir libnautilus-extension-4`. `sudo` is required because Nautilus loads native extension modules from its system extension directory; it does not scan a per-user extension directory. Packagers can stage the install with `make DESTDIR="$PWD/stage" install`.

Restart Files so the running process loads the new module:

```sh
nautilus -q
```

This closes all open Files windows. Reopen Files and right-click an image.

Uninstall:

```sh
sudo make uninstall
nautilus -q
```

### Verify the installation

Confirm the module is present using the command for your install method:

```sh
# Debian / Ubuntu package
dpkg -L nautilus-plugin-image-jpg | grep libnautilus-image-jpg.so

# Arch Linux package
pacman -Ql nautilus-plugin-image-jpg | grep libnautilus-image-jpg.so

# Source install
EXT_DIR="$(pkg-config --variable=extensiondir libnautilus-extension-4)"
ls -l "$EXT_DIR/libnautilus-image-jpg.so"
```

Then right-click a supported local non-JPEG image, for example a PNG or WebP. The menu should contain **Convert to JPEG** above **Properties**.

## Usage

1. Open a folder in Files.
2. Right-click a supported non-JPEG image, or select several supported images and right-click one of them.
3. Choose **Convert to JPEG**.
4. Wait for the desktop notification. On success it shows the new filename, such as `holiday.jpg` or `holiday-1.jpg`. The new file appears in the same folder through Files' normal directory monitoring.
5. If conversion fails, a high-priority notification names the file and error. No partial output is left behind.

You do not need to open the image first. The action works from icon/grid view and list view wherever Files shows the standard context menu.

## Architecture at a glance

The project has two runtime components plus their tests.

| Component | Location | Responsibility |
| --- | --- | --- |
| Nautilus menu provider | [`src/jpg-extension.c`](src/jpg-extension.c) | Implements `NautilusMenuProvider`; validates the selection; builds the **Convert to JPEG** item; copies selected paths into an async `GTask`; sends result notifications. |
| Conversion engine | [`src/jpg.c`](src/jpg.c), [`src/jpg.h`](src/jpg.h) | Maps extensions to enabled GdkPixbuf formats; excludes JPEG; loads and orients images; flattens alpha; encodes JPEG; publishes under the first free `<stem>[-N].jpg` name without overwriting. |
| Engine tests | [`tests/test-jpg.c`](tests/test-jpg.c) | Tests naming and suffixes, format round-trips, read-only formats, alpha flattening, collisions, failure cleanup, permissions, Unicode, and orientation. |
| Extension tests | [`tests/test-extension.c`](tests/test-extension.c) | Loads the real shared module with a test `GTypeModule`, mocks `NautilusFileInfo`, and tests menu filtering and async activation. |

```mermaid
flowchart LR
    A[Files selection] -->|get_file_items| B[Nautilus menu provider]
    B -->|Convert to JPEG activated| C[GTask worker thread]
    C --> D[Conversion engine]
    D -->|GdkPixbuf load + orient + flatten alpha| E[Temp JPEG in target folder]
    E -->|atomic link to first free suffix| F["&lt;name&gt;.jpg, &lt;name&gt;-1.jpg, ..."]
    C -->|completion on main loop| G[GNotification via running Files app]
```

### Data flow

1. Files calls `get_file_items()` on the `ImageJpgProvider` object with the selected `NautilusFileInfo` objects.
2. The provider accepts the selection only if every file is not gone, is a regular file, has MIME type under `image/*`, is not MIME type `image/jpeg`, has a local path, and has an extension belonging to an enabled non-JPEG GdkPixbuf format.
3. The menu item stores the local paths. Activating it copies them into a `ConversionJob` and runs conversion in a `GTask` worker thread, so the GTK main loop is not blocked.
4. For each file, the conversion engine verifies the extension maps to a readable non-JPEG GdkPixbuf format, rejects files whose content is actually JPEG, loads pixels with GdkPixbuf, applies embedded EXIF/TIFF orientation, and flattens any alpha channel onto white.
5. The engine encodes the RGB pixels as JPEG at quality 92 into a hidden temporary file in the destination directory, sets its mode to the source file's mode, then atomically publishes it under the first free name `<stem>.jpg`, `<stem>-1.jpg`, `<stem>-2.jpg`, ... . On failure it unlinks the temporary file.
6. When all files finish, the `GTask` completion callback runs on the main loop and sends one `GNotification` through `g_application_get_default()`, which is the running Files application. Notification ID `image-jpg-result` replaces the previous result notification instead of stacking.

### Design decisions

- **Native C rather than a script:** the menu entry is a real top-level `NautilusMenuItem`, not an entry in the nested Scripts submenu, and it has no Python or external process dependency.
- **GdkPixbuf only:** no ImageMagick/GraphicsMagick process is spawned. Any GdkPixbuf-readable format other than JPEG is accepted, including formats that have no writable GdkPixbuf saver; output is always JPEG through the standard GdkPixbuf JPEG saver.
- **Readable input formats, not writable:** unlike same-format conversion, converting to JPEG only requires decoding the source, so GIF, SVG, and other read-only formats are eligible whenever their loaders exist.
- **All-or-nothing menu visibility:** showing the action only when every selected file is convertible avoids partially converting a mixed selection without telling the user.
- **Never overwrite:** predictable non-destructive naming (`<stem>.jpg`, `<stem>-1.jpg`, ...) plus atomic hard-link publication avoids ever replacing existing files, even when two conversions target the same image concurrently.
- **White alpha flattening:** JPEG cannot store transparency, so compositing over white matches typical image-conversion behavior and avoids undefined transparent color bleed.
- **Notifications through Files:** sending via the Files `GApplication` gives native notifications without shipping a separate notification daemon or desktop entry.
- **Single shared module across packages:** the `.deb`, Arch package, and source install all ship the same `libnautilus-image-jpg.so`; packaging only adds metadata, dependencies, and docs.

## Repository map

```text
.
├── LICENSE                          # MIT license
├── Makefile                         # build, test, install, uninstall, clean
├── README.md
├── debian/                          # Debian/Ubuntu packaging
│   ├── changelog                    # 1.0.0-1
│   ├── control                      # source and binary package metadata
│   ├── copyright                    # MIT copyright for Debian
│   ├── docs                         # installs README.md
│   ├── install                      # installs the extension module
│   ├── rules                        # debhelper build, test, and install rules
│   └── source/format                # 3.0 (quilt)
├── packaging/
│   └── arch/
│       └── PKGBUILD                 # Arch package building tag v1.0.0
├── src/
│   ├── jpg.h                        # conversion engine API
│   ├── jpg.c                        # GdkPixbuf conversion, naming, atomic publish
│   └── jpg-extension.c              # NautilusMenuProvider, GTask, GNotification
└── tests/
    ├── test-jpg.c                   # engine tests
    └── test-extension.c             # module-loading and provider tests
```

`build/`, `debian/.debhelper/`, `debian/tmp/`, `packaging/arch/src/`, `packaging/arch/pkg/`, and generated package files are ignored by Git. There are no configuration files, environment variables, background services, or runtime state.

## Tech stack

| Technology | Role |
| --- | --- |
| C | Extension and conversion engine implementation |
| GLib / GObject / GIO | Object system, async `GTask`, `GNotification`, MIME matching |
| GdkPixbuf 2 | Image decoding, EXIF/TIFF orientation, alpha flattening, JPEG encoding |
| Nautilus Extension API 4 (`libnautilus-extension-4`) | `NautilusMenuProvider`, `NautilusMenuItem`, `NautilusFileInfo` |
| GNU Make + pkg-config | Build, test, and source installation |
| GLib `GTest` and `GModule` | Unit tests and loading the real extension module in tests |
| `dpkg-buildpackage` + `debhelper` | Debian/Ubuntu `.deb` packaging |
| `makepkg` + `PKGBUILD` | Arch Linux package building |

Source builds were tested on CachyOS/Arch with GNOME Files 51.2, GCC 16.2.1, GdkPixbuf 2.44.8, and GLib 2.90.2. Release package verification is summarized under [Compatibility and support](#compatibility-and-support).

## Building and testing manually

```sh
make                         # build/libnautilus-image-jpg.so
make test                    # build and run both test binaries
./build/test-jpg             # engine tests only
./build/test-extension       # extension provider tests only
make clean                   # remove build/
```

`make test` runs 10 engine tests and 3 extension tests:

- **Engine:** output-path rules and collision suffixes, round-trips through every available readable format, read-only formats (GIF/SVG when loaders exist), alpha flattening onto white, collision and gap handling with sentinel preservation, failure cleanup and rejection of JPEG sources, permission preservation, read-only directory handling, Unicode filenames, and TIFF orientation.
- **Extension:** menu filtering (MIME, JPEG exclusion, file type, remote URIs, unsupported formats, mixed selections), loading the real `.so` through Nautilus module entry points, freeing the menu item before the worker finishes, multi-file activation with collision suffixing, and partial-failure cleanup.

## Building release packages

Release **1.0.0** is the version in `debian/changelog` (`1.0.0-1`) and `packaging/arch/PKGBUILD` (`pkgver=1.0.0`, `pkgrel=1`). The Makefile passes hardening/linker flags from the environment, so both packaging systems apply their standard build flags.

### Debian / Ubuntu `.deb`

On Debian 12+ or Ubuntu 24.04+ with `build-essential`, `debhelper`, `pkg-config`, `libnautilus-extension-dev`, and `libgdk-pixbuf-2.0-dev`:

```sh
dpkg-buildpackage -b -us -uc
```

This builds and tests in the source tree, then writes the binary package and related files to the parent directory:

```text
../nautilus-plugin-image-jpg_1.0.0-1_amd64.deb
```

Build on the oldest Debian/Ubuntu release you intend to support so the resulting binary does not require a newer glibc. The release `.deb` is built in a clean Debian 12 container.

### Arch Linux package

```sh
cd packaging/arch
makepkg -f
```

`makepkg` fetches the pinned `v1.0.0` git tag, builds, runs `make test`, and writes:

```text
nautilus-plugin-image-jpg-1.0.0-1-x86_64.pkg.tar.zst
```

Run `makepkg -si` instead of `makepkg -f` to install the result immediately. Build in a clean Arch Linux environment (container or chroot) so `makepkg.conf` uses generic `x86_64` flags rather than machine-specific tuning.

### Checksums and release assets

Each release attaches:

- `nautilus-plugin-image-jpg_1.0.0-1_amd64.deb`
- `nautilus-plugin-image-jpg-1.0.0-1-x86_64.pkg.tar.zst`
- `SHA256SUMS`

The packages are currently unsigned; verify the downloaded files against `SHA256SUMS` before installing. GitHub's auto-generated source archives for tag `v1.0.0` are listed alongside the packages if you prefer building from a source snapshot.

## Troubleshooting

| Symptom | Likely cause | Fix |
| --- | --- | --- |
| `apt install ./...deb` cannot satisfy `nautilus (>= 43~)` | Distribution ships Nautilus 42 or older (for example Ubuntu 22.04). | Upgrade to Debian 12+/Ubuntu 24.04+, or build from source on a system with Nautilus 43+. |
| `dpkg -i` reports missing dependencies | Local `dpkg` does not resolve dependencies from a `.deb` file. | Run `sudo apt-get install -f` afterwards, or use `sudo apt install ./nautilus-plugin-image-jpg_1.0.0-1_amd64.deb`. |
| Package architecture error (`wrong ELF class`, `amd64`/`x86_64`) | Release packages are x86-64 only. | Build from source on ARM or other architectures. |
| `Package libnautilus-extension-4 was not found` during `make` | Source build dependencies are missing, or Nautilus is older than API 4. | Install the packages from [Build dependencies by distribution](#build-dependencies-by-distribution). |
| **Convert to JPEG** missing after installation | The running Files process loaded modules before installation. | Run `nautilus -q`, reopen Files, and right-click the image again. |
| Menu item missing for all images after package install | Module not installed where Nautilus scans, or failed to load. | Check the module path with the command in [Verify the installation](#verify-the-installation), then run `ldd` on the module to check for missing libraries. |
| Menu item missing for one specific image | File is already JPEG (`image/jpeg`), has no extension, is remote, selection is mixed, MIME type is not `image/*`, or no readable GdkPixbuf loader is installed for that extension. | Check the extension against [Supported formats](#supported-formats). Select only supported local non-JPEG images. |
| Notification says `Could not read image: ...` | File is corrupt, truncated, or its actual content cannot be decoded by GdkPixbuf. | Re-export or repair the source image. The original and any existing `.jpg` copies remain untouched. |
| Notification says `Could not create temporary file` or similar permission error | Destination folder is not writable by your user. | Fix folder permissions or choose an image in a writable folder. |
| Converting the same image repeatedly creates `photo-1.jpg`, `photo-2.jpg`, ... | Expected behavior: existing files are never overwritten. | Delete or rename old outputs first if you want to reuse `photo.jpg`. |
| No desktop notification appears | Do Not Disturb is enabled or notifications are disabled for Files. | Check the destination folder; the file is still written. |
| `nautilus -q` reports no running instance | Files was not running, or another file manager is in use. | Open Files. This extension targets GNOME Files (Nautilus), not Nemo, Caja, Dolphin, or Thunar. |

To inspect load-time warnings, quit Files and start it from a terminal:

```sh
nautilus -q
nautilus --new-window "$HOME/Pictures"
```

## Compatibility and support

- **Desktop:** GNOME Files (Nautilus) with extension API 4. The module is not compatible with Nautilus 42 or older, which used extension API 3.
- **Prebuilt packages (v1.0.0):** `.deb` for `amd64` on Debian 12+ and Ubuntu 24.04+; `.pkg.tar.zst` for `x86_64` Arch Linux. Package installation and extension provider tests are verified on Debian 12, Ubuntu 24.04, and Arch Linux.
- **Source:** Linux/Unix-like systems with Nautilus 43+, GLib, GIO, GdkPixbuf, and a C toolchain. Verified on CachyOS/Arch with GNOME Files 51.2.
- **Issues:** report bugs and feature requests at [github.com/kkazakov/nautilus-plugin-image-jpg/issues](https://github.com/kkazakov/nautilus-plugin-image-jpg/issues).
- **Source:** [github.com/kkazakov/nautilus-plugin-image-jpg](https://github.com/kkazakov/nautilus-plugin-image-jpg).
