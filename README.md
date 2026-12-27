# Spectacle - The KDE Screenshot Utility

Spectacle is a screenshot taking utility for the KDE desktop. Spectacle
can also be used in non-KDE X11 desktop environments.

## This fork (branch `mine`)

A personal build of Spectacle 6.3.6 for Debian 13 (trixie) with Plasma 6.3,
adding a few things from [Shottr](https://shottr.cc/). It is not meant for
upstream KDE.

### What's added

**Single-key annotation tools.** While annotating, press a letter to pick a tool:

| Key | Tool | Key | Tool | Key | Tool |
|---|---|---|---|---|---|
| C | Crop | L | Line | X | Pixelate |
| V | Select | A | Arrow | B | Blur |
| P | Freehand | R | Rectangle | T | Text |
| H | Highlighter | E | Ellipse | N | Number |
| M | None (editor only) | Z | Magnifier | | |

The keys are off while you type into a text annotation; press Esc to finish
the text. Tooltips show each tool's key.

**Magnifier.** Press Z and drag over something small. A lens with an enlarged
view of it appears next to it, connected by a line. Hold Shift for a perfect
circle or square.

- Drag the lens or the small shape to move either one. With the Select tool (V)
  you can also resize the lens, which shows more or less at the same zoom.
- The toolbar has the zoom (2x to 10x), circle or box, line color and width. To
  change an existing one, select it first (V).
- It shows the annotations too, including those you add later. If you blur
  something, it's blurred in the lens as well.
- Screenshot pixels stay sharp squares. Annotations are redrawn at the larger
  size.

**Copy at a size.** The toolbar shows `Copy: 25% 50% 100% 200%`:

| Size | Shortcut | For |
|---|---|---|
| 25% | Ctrl+Alt+C | chat apps with upload limits |
| 50% | Ctrl+Shift+C | Discord and the like |
| 100% | Ctrl+C | a normal copy |
| 200% | Ctrl+Alt+Shift+C | pixel art: every pixel becomes a sharp 2x2 block |

**Extract Text (OCR).** The Extract Text button, or Ctrl+O, copies the text in
the screenshot (or in the selected region) to the clipboard, using Tesseract.
A notification offers to open it in a text editor, and Export > Extract Text by
Language reads other languages if their Tesseract data is installed (e.g.
`tesseract-ocr-deu`). It is tuned for screen text: dark and light themes,
coloured bars, sidebars, terminals. Known limit: fonts with a dotted or slashed
zero (e.g. Hack) at very small sizes can read 0 as 8, 6 or @.

**Capture Previous Region.** Shift+Alt+6 opens the region overlay with the last
region already selected. Annotate or adjust it, then press Enter (or copy, save
or scroll as usual). It is remembered across restarts. Change the key in System
Settings > Keyboard > Shortcuts > Spectacle (shown there as Alt+^).
`spectacle --previous-region` does the same, and with `-b` it captures the
region right away.

**Scrolling screenshots.** Select a region over something that scrolls and press
S, or click Scroll in the toolbar. Spectacle turns the mouse wheel over the
region, down to the end, and joins the pages into one image. Esc (or the Print
key) stops early and keeps what it has so far. Leave the mouse alone meanwhile.

- It starts at the current scroll position, so scroll to the top first if you
  want everything.
- Sticky headers and footers appear once. A sidebar or floating button that
  stays in place repeats, so leave it out of the selection.
- The region must be at least 80x80. A taller one needs fewer steps.
- Up to 32000 pixels high, the result opens in the editor as usual. Anything
  taller is saved straight to one PNG file, however long the page is (up to a
  million pixels), and a notification tells you where. Many apps can't open such
  an image: GIMP can, Gwenview and Chrome gave up on one of 1785x447618.
- If pictures load slowly, it waits up to 4 seconds per step for them. One that
  takes longer can still be missing.
- Annotations made before scrolling are dropped; annotate the result instead.
- It needs Plasma on Wayland.

The branch also includes the upstream fixes Debian applies to its 6.3.5
package.

### Install

Only for Debian 13 (trixie) with Plasma 6.3. The quick way is the ready-made
package from the [releases page](https://github.com/grymmjack/spectacle/releases):

```sh
wget https://github.com/grymmjack/spectacle/releases/download/v6.3.6-mine9/kde-spectacle_6.3.6-0+mine9_amd64.deb
sudo apt install -y ./kde-spectacle_6.3.6-0+mine9_amd64.deb
sudo apt-mark hold kde-spectacle
```

To build it yourself instead you need `git` and `podman`. The package is built
in a trixie container, so no build dependencies go on your system.

```sh
git clone -b mine https://github.com/grymmjack/spectacle.git
cd spectacle
packaging/build-deb.sh
sudo apt install -y ./packaging/out/kde-spectacle_6.3.6-0+mine9_amd64.deb
sudo apt-mark hold kde-spectacle
```

The first build downloads Debian's image and the build dependencies (about
3 GB, several minutes); later builds are quicker. The package replaces
Debian's `kde-spectacle` and pulls in `tesseract-ocr-eng`. The hold stops apt
from swapping Debian's version back in. Close any open Spectacle window
afterwards so the new one starts.

### Update

Pull, give the build a new version at the top of `debian/changelog` (e.g.
`4:6.3.6-0+mine10`), build, and install it over the held package:

```sh
git pull
packaging/build-deb.sh
sudo apt install -y --allow-change-held-packages ./packaging/out/kde-spectacle_<version>_amd64.deb
```

`build-deb.sh` builds the committed `HEAD`; commit your changes first.

### Go back to Debian's Spectacle

```sh
sudo apt-mark unhold kde-spectacle
sudo apt install --allow-downgrades kde-spectacle=4:6.3.5-2
```

### When Plasma is upgraded

Spectacle has to match the Plasma libraries it runs with. Before upgrading past
Plasma 6.3, rebase `mine` onto the matching upstream `Plasma/x.y` branch and
rebuild; until then the hold keeps this build in place.

---

*The sections below are upstream KDE's and apply to Spectacle itself, not this fork.*

## Contributing

Spectacle is developed under the KDE umbrella and uses KDE infrastructure
for development.

Please see the file CONTRIBUTING for details on coding style and how
to contribute patches. Please note that pull requests on GitHub aren't
supported. The recommended way of contributing patches is via KDE's
instance of GitLab at https://invent.kde.org/graphics/spectacle.

## Release Schedule

Spectacle is released by KDE's release service and has three
major releases every year. They are numbered YY.MM, where YY is the two-
digit year and MM is the two-digit month. Major releases are made in April,
August and December every year. The Spectacle version follows the KDE
release service version.

## Reporting Bugs

Please report bugs at KDE's Bugzilla, available at https://bugs.kde.org/

For discussions, the #kde-devel IRC channel and the kde-devel mailing list
are good places to post.

