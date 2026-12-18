# Vacuum Chat

Vacuum Chat is a Qt 6 desktop messaging application with a modular plugin
architecture. It offers XMPP, Matrix, APRS Chat, and Meshcore plugin,
with shared interfaces for conversations, presence, rosters, notifications, and
message display.

Vacuum Chat is a hard fork of [Vacuum-IM](https://github.com/vacuum-im/vacuum-im). Thanks
to the original authors.

## Features

- XMPP accounts, presence and contact rosters
- One-to-one chats and multi-user chat rooms
- Message history and archive support
- File transfer, notifications, and configurable message styles
- Extensible functionality provided by loadable plugins
- Matrix rooms and conversations integrated into the shared chat UI
- Optional Matrix end-to-end encryption support when `libolm` is available at
  build time
- MeshCore account

| Chat Protocol | Status | Comment |
|---------------|--------|-----------------------------------------------|
| Matrix        | ✔️     | Integrated with rooms, messages, reactions, e2ee, etc. |
| XMPP          | ✔️     | Classic protocol supporting PubSub, MUC, and offline messages. |
| Meshcore      | ✔️     | Custom distributed architecture for decentralized communication. |
| IRC           | -      | Planned for future release, no release date yet. |

## Requirements

- CMake 3.16 or newer
- A C++ compiler supported by Qt 6
- Qt 6 components: Core, Gui, Widgets, Network, Xml, and Sql
- Python 3 for the protocol smoke tests

Matrix encryption dependencies are optional. CMake enables Matrix E2EE when it
finds `libolm`; OpenSSL enables the Matrix Secure Secret Storage (SSSS)
functionality. Without these libraries, the corresponding Matrix cryptographic
features are disabled.

## Spell checking

The Spell Checker plugin needs a Hunspell dictionary for the selected language;
installing the Hunspell library alone is not enough. A dictionary consists of a
matching `.dic` and `.aff` file. On Linux, dictionaries are searched in
`/usr/share/hunspell` and `/usr/share/myspell`, as well as the plugin data
folder's `spelldicts` directory. On OS/2 and Windows, place them in a `hunspell`
folder next to the application. Enable the Spell Checker plugin and select an
installed dictionary from the editor's context menu. Spell checking is
unavailable when no matching dictionary is found.

## Build

Configure and build the main application from the repository root:

```sh
mkdir build
cd build
cmake -DRUN_FROM_BUILD_DIR=ON -DHAVE_OLM=1 ..
make
```

Matrix encryption support is detected from the available `libolm` and OpenSSL
dependencies; no `HAVE_OLM` CMake option is required.

### Native build on OS/2

A native build requires an OS/2 C++ compiler supported by the installed Qt 6
package, the Qt 6 development files for Core, Gui, Widgets, Network, Xml, and
Sql, and OS/2 builds of CMake and Make. Ensure the compiler, CMake, Make, Qt
headers, libraries, and Qt CMake package files are available in the OS/2 build
environment. From the repository root, configure and build in a fresh directory:

```sh
mkdir build
cd build
cmake -DRUN_FROM_BUILD_DIR=ON -DHAVE_OLM=1 -DBUILD_SHARED_LIBS=ON ..
make
```

The `OS2` CMake platform branch applies the OS/2-specific compiler and linker
settings. If CMake cannot locate Qt, set `CMAKE_PREFIX_PATH` to the prefix where
the native OS/2 Qt 6 package is installed. The build command produces build
tree artifacts; it does not install them or prove that the application runs on
OS/2.

### Cross-compiling for OS/2 from Linux

Cross-compiling requires a working OS/2 target compiler/sysroot and an installed
OS/2 Qt 6 target package, plus a separate native Linux Qt 6 host-tools
installation. The target Qt libraries and CMake packages are used for linking;
Linux host tools such as `moc`, `rcc`, and `uic` must come from the host Qt
installation. Do not use OS/2 executables as host tools or mix host Qt libraries
into the target link.

Enter the `/data/shell.nix` environment first so `OS2EMX_PREFIX` and the target
tools are available. Set `QT_BASE_SOURCE` to the Qt 6.2 OS/2 source tree, and
set `QT_OS2_PREFIX` and `QT_HOST_PREFIX` to the target Qt installation and the
native Linux Qt host-tools installation respectively. In the current setup the
host tools are packaged in the same prefix, so `QT_HOST_PREFIX` defaults to
`QT_OS2_PREFIX`. Use a build directory outside the source tree and configure
with the Qt OS/2 toolchain directly; the installed `qt.toolchain.cmake` has a
stale default chainload path.

```sh
QT_BASE_SOURCE="${QT_BASE_SOURCE:-$HOME/Projekte/os2/crosscompiling/qt6-base-os2}"
QT_OS2_PREFIX="${QT_OS2_PREFIX:-${OS2EMX_PREFIX:?Enter /data/shell.nix first}}"
QT_HOST_PREFIX="${QT_HOST_PREFIX:-$QT_OS2_PREFIX}"
BUILD_DIR="${BUILD_DIR:-$HOME/.cache/vacuum-os2/os2-build}"
VACUUM_SOURCE="$(pwd)"

mkdir -p "$BUILD_DIR"
cmake -S "$VACUUM_SOURCE" -B "$BUILD_DIR" \
  -G "Unix Makefiles" \
  -DCMAKE_MAKE_PROGRAM="$(command -v make)" \
  -DCMAKE_TOOLCHAIN_FILE="$QT_BASE_SOURCE/cmake/qt6-os2.cmake" \
  -DOS2EMX_PREFIX="$QT_OS2_PREFIX" \
  -DCMAKE_PREFIX_PATH="$QT_OS2_PREFIX" \
  -DQt6_DIR="$QT_OS2_PREFIX/lib/cmake/Qt6" \
  -DQt6Core_DIR="$QT_OS2_PREFIX/lib/cmake/Qt6Core" \
  -DQt6Gui_DIR="$QT_OS2_PREFIX/lib/cmake/Qt6Gui" \
  -DQt6Widgets_DIR="$QT_OS2_PREFIX/lib/cmake/Qt6Widgets" \
  -DQt6Network_DIR="$QT_OS2_PREFIX/lib/cmake/Qt6Network" \
  -DQt6Xml_DIR="$QT_OS2_PREFIX/lib/cmake/Qt6Xml" \
  -DQt6Sql_DIR="$QT_OS2_PREFIX/lib/cmake/Qt6Sql" \
  -DQt6SerialPort_DIR="$QT_OS2_PREFIX/lib/cmake/Qt6SerialPort" \
  -DQT_HOST_PATH="$QT_HOST_PREFIX" \
  -DQT_HOST_PATH_CMAKE_DIR="$QT_HOST_PREFIX/lib/cmake" \
  -DQt6CoreTools_DIR="$QT_HOST_PREFIX/lib/cmake/Qt6CoreTools" \
  -DQt6GuiTools_DIR="$QT_HOST_PREFIX/lib/cmake/Qt6GuiTools" \
  -DQt6WidgetsTools_DIR="$QT_HOST_PREFIX/lib/cmake/Qt6WidgetsTools" \
  -DRUN_FROM_BUILD_DIR=OFF \
  -DBUILD_TESTING=ON \
  -DBUILD_SHARED_LIBS=ON \
  -DCMAKE_BUILD_TYPE=Release

cmake --build "$BUILD_DIR" --parallel 2

```

Keep the target Qt prefix, host Qt prefix, and build directory separate. If the
OS/2 Qt installation or toolchain changes, use a new build directory rather
than reusing a CMake cache configured with different compiler or Qt paths. Check
the configure summary and `CMakeCache.txt` to confirm that Qt target packages
come from `QT_OS2_PREFIX`, while `QT_HOST_PATH` and the `Qt6*Tools_DIR`
packages come from `QT_HOST_PREFIX`. A successful cross-build only produces
OS/2 build artifacts; installation, transfer to an OS/2 system, and runtime
verification are separate steps.

### WarpIN installer for OS/2

An OS/2 build also defines a `wpi` target. Build the application first, then
create the WarpIN installer from inside the `/data/shell.nix` environment:

```sh
nix-shell /data/shell.nix --run 'cmake --build "$BUILD_DIR" --parallel 2 && cmake --build "$BUILD_DIR" --target wpi'
```

The result is `packages/vacuum-im-<version>-os2.wpi`. It contains the loader,
all plugins, resources, the Qt 6 DLLs and plugins, OpenSSL, the pthreads
import runtime, and the kLIBC/GCC runtime DLLs. A WarpIN installation
therefore needs no separately installed Qt or compiler runtime. Translation
catalogs are included only if the build actually produced `.qm` files. The
SDK (headers and CMake files for plugin development) is deliberately excluded.
The generator
(`src/packages/make_wpi.py`) needs only Python's standard library; the install
script template is `src/packages/vacuum.wis.in`. Use the cache variables
`VACUUM_WPI_OUTPUT` and `VACUUM_WPI_STAGE` to change the output paths.

### Emoji and UI fonts on OS/2

A standalone WarpIN installer that installs both emoje font families into `C:\PSFONTS`
for all Qt applications is available at:

```
https://github.com/OS2DLLS/os2-emoji-font-package.git
```

## Packaging under Linux

On Linux, CPack can create a Debian package; when `bsdtar` and `zstd` are
available, its default generator set also creates an Arch Linux
`.pkg.tar.zst` package:

```sh
mkdir build
cd build
cmake -DRUN_FROM_BUILD_DIR=OFF -DHAVE_OLM=1 -DCPACK_BINARY_DEB=true ..
make package
```

## Tests

Run the project checks with:

```sh
make check
```

This builds the `chatmessagehandler` and `recentcontacts` targets, runs the
Matrix protocol smoke suite, and checks the Git diff for whitespace errors. The
Matrix smoke suite uses a local mock HTTP server and does not require a live
homeserver.

An optional live Matrix smoke test runs when all of these environment variables
are set:

- `MATRIX_HOMESERVER`
- `MATRIX_ACCESS_TOKEN`
- `MATRIX_USER_ID`
- `MATRIX_HOME_ROOM`

Keep access tokens private; do not commit them or place them in this README.

## Project layout

- `src/interfaces/` — protocol-neutral plugin and application interfaces
- `src/plugins/` — XMPP, Matrix, chat UI, roster, notification, and other
  plugins
- `src/utils/` — shared application utilities
- `tests/` — protocol and integration smoke tests

## License

Vacuum Chat is distributed under the GNU General Public License, version 3. See
[`COPYING`](COPYING) for the full license text.

## Screenshots

![clipboard_20261005093357.bmp](vx_images/clipboard_20261005093357.bmp)
