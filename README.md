# WiiBrowser Lite

WiiBrowser Lite is a small, work-in-progress web browser for the original Nintendo Wii. It runs from the Homebrew Channel.

**Note:** This is a test build and is not ready for public release. Do not use it for logins, passwords, or private accounts. See [TODO.md](TODO.md) for everything that still needs to be done.

## What works

- Simple web pages, links, and basic forms
- `http://` websites
- PNG and JPEG pictures (within size limits)
- Bookmarks and browsing history
- On-screen keyboard and USB keyboard
- Saving files and screenshots to an SD card or USB drive

## What does not work yet

- **Safe `https://` websites:** The Docker test build only supports `http://`. Opening an `https://` link shows an error instead of switching to an unsafe `http://` connection.
- **Modern web features:** No JavaScript, no videos, no GIF or BMP pictures, no file uploads, no unzipping files, no auto-updates, and no Wii Menu forwarder channel.
- **Big or heavy sites:** Large pages and big pictures may be cut off or show empty boxes. Some pictures leave fixed empty space while loading.

## How to install for testing

1. Back up your SD card or USB drive first.
2. Unzip the test package to the top folder of your SD card or USB drive (FAT format). You should end up with this folder:

```text
apps/wiibrowser/
  boot.dol
  meta.xml
  icon.png
  wiibrowser.cfg
  cacert.pem
  TODO.md
  README.md
  licenses/
```

3. Keep `cacert.pem` in the same folder as `boot.dol`, and make sure your Wii clock is set to the right date and time.
4. Open the **Homebrew Channel** on your Wii and launch **WiiBrowser Lite**.
5. In the HTTP-only test build, type an `http://` address (for example, `http://example.com/`). The default `https://` homepage will not load in that build.

**Warning:** Do not remove or swap your SD card or USB drive while the browser is running.

### How to uninstall

Copy any downloads or bookmarks you want to keep to a computer, then delete the `apps/wiibrowser/` folder. Nothing is installed to the Wii's internal memory.

## Controls

Using a **Wii Remote**:

- **Point + A:** Select or click
- **D-pad:** Scroll the page
- **Hold B + move pointer:** Drag to scroll
- **Plus (+) / Minus (-):** Show or hide the toolbar
- **1:** Save a screenshot
- **2:** Reset the page view
- **HOME:** Exit the browser

On the **Wii console**:

- **RESET:** Return to the Wii Menu
- **POWER:** Turn off the Wii

Classic Controller and GameCube controller support still needs testing on real Wii hardware. A USB keyboard works only when a typing box is open.

## Files, downloads, and backups

- **Downloads:** Files download to a `.part` file first. If a download fails or is stopped, the `.part` file stays on your drive so you can look at it or delete it yourself.
- **Replacing files:** Before replacing an existing file, the browser asks you and keeps the old copy as a `.bak` or `.download.bak` file. If that backup file already exists, pick a different file name.
- **Settings, bookmarks, and history:** The browser saves updates using `.new` and `.bak` files. If a file is damaged or a save was cut off, the browser stops saving over it so you do not lose your data. Close the browser, back up all `.new`, `.bak`, and live files on a computer, and restore the good copy by hand.

## Building and testing

### Run tests on your computer

Needs Python 3, GNU Make, a C/C++ compiler, `flex`, and `bison`:

```sh
make check   # Check project files, images, and settings
make test    # Run checks plus safety and page-reading tests
```

### Build for Wii with Docker (HTTP-only test build)

With Docker running:

```sh
docker build -f scripts/Dockerfile.wii -t wiibrowser-lite-build .
docker run --rm -v "$PWD:/work" wiibrowser-lite-build
```

This creates `boot.dol` and `boot.elf` in the main folder. It is an HTTP-only test build because safe HTTPS support is still unfinished.

### Build for Wii with devkitPro on your computer

If you already have devkitPro and the needed Wii libraries installed:

```sh
export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitPPC/bin:$DEVKITPRO/tools/bin:$PATH"
make -j2
make package   # Makes a test ZIP in build/
```

## Bugs, credits, and license

- **Report bugs:** Open an issue at <https://github.com/bastiro03/WiiBrowser-Lite/issues> with your Wii setup, controller, storage type, and steps to repeat the problem.
- **Credits:** Based on the original WiiBrowser by [gave92](https://github.com/gave92), with parts from WiiXplorer (Dimok), libwiigui/WiiMC (dborth/Tantric), htmlcxx, and DejaVu Sans fonts (see `assets/fonts/LICENSE-DejaVu.txt`).
- **License:** The main license file is [LICENSE](LICENSE) (GPLv3). Some older files still need a license check before any public release; see [TODO.md](TODO.md).
