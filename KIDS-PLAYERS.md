# The grandkids' players (HiBy R1)

How to build, personalise, flash and fix the kids' players with no AI and no
internet beyond the one-time downloads. Everything here is plain files and
commands.

## What makes a player "theirs"

The firmware is the same on every player. What is personal lives on the
microSD card, in three folders made by `sonix-player/tools/card_kit.py`:

| On the card              | What it does                                   |
|--------------------------|------------------------------------------------|
| `Tiles/menu.txt`         | Which tiles the main menu shows (fewer buttons)|
| `Tiles/music.png`        | Their photo on the big Music tile              |
| `Bootlogo/<Name>.png`    | "Hi <Name>!" start-up picture                  |
| `Bootlogo/<Name> Library.png` | Their Momo's Library card as a start-up picture |
| `Screensaver/NN.jpg`     | Family pictures slideshow                      |
| `Music/`, `Audiobooks/`, `Ebook/`, `Games/GB` | Their music, stories, picture books, Game Boy games |
| `ReadAlong/<Book>/`     | Read-along picture books (see below)           |

The pictures only show in the **Artwork** tile style: Settings > Appearance >
Tiles > Artwork. Without it the menu is plain icons on cards.

## Make a card kit

    pip install pillow
    python3 sonix-player/tools/card_kit.py --name Miles \
        --photo miles.jpg --card miles-card.png --slideshow family/*.jpg \
        --menu music,audiobooks,books,flappy_bird --out kits/Miles

Leave `--photo` out and the boot logo shows the cat instead. `--card` takes a
finished portrait picture, such as their Momo's Library card downloaded from
Canva as a PNG (Share > Download > PNG, their page only), and adds it as a
second boot logo to pick from. The kids' photos and cards used for the first
kits are in the Drive folder "Grandkids Players (HiBy R1) - Christmas 2026",
inside the kits zip under `source/`. Copy everything
inside `kits/Miles/` onto the root of the card.

More slideshow pictures later: on the iPhone, Photos > Albums > People > the
child, pick, Share > Google Drive into a folder; then on any computer with
Python, `pip install pillow pillow-heif` and run `card_kit.py` again with
`--slideshow` pointing at them, or just convert them to baseline JPEG,
portrait, at most 480 x 800, named `01.jpg`, `02.jpg`... in `Screensaver/`.

## Read-along books

The **Read Along** tile (`read_along` in `Tiles/menu.txt`) is the old
"book and tape" set: tap a book on the shelf, the story plays and the pages
turn themselves. Three big buttons under the page, sized for small hands: back
a page, play/pause, on a page (the story jumps with a turn). A tap on the
picture pauses and resumes. Swipe in from the left edge to leave.

Each book is one folder on the card:

    ReadAlong/101 Dalmatians/
        cover.jpg          the picture on the shelf (optional)
        pages/01.jpg ...   the pages, square, 480 x 480, baseline JPEG
        story.mp3          the recording (MP3, M4A, AAC, OGG, FLAC or WAV)
        pages.txt          "page second" per line, e.g. "2 35.4": page 2
                           starts 35.4 seconds into the recording

Make one from a scanned book (a PDF) and its recording:

    pip install pymupdf pillow
    python3 sonix-player/tools/readalong_book.py --name "101 Dalmatians" \
        --pdf 101dalmatians.pdf --first 3 --last 26 --cover 1 \
        --audio story.mp3 --times pages.txt --out kits/Miles

`--first`/`--last` are the PDF pages of story page 1 and the last story page
(the PDF viewer's numbers; the Disney read-alongs have the cover on page 1 and
the story on pages 3 to 26). Write `pages.txt` by playing the recording and
noting the seconds at each bell, then the seconds where the words of a page
with no bell begin (the left-hand pages of a spread). `readalong_chimes.py`
lists bell candidates from a WAV of the recording
(`ffmpeg -i story.mp3 -ac 1 -ar 22050 story.wav`) to save the listening.
Without `pages.txt` the pages turn by hand only. Copy the `ReadAlong` folder
onto the card.

The recordings of the kids' books are their Yoto cards: the Yoto app (or the
Yoto MCP's card content) gives each chapter's audio file. 101 Dalmatians is
the 13-minute "Dalmations" track, with the bell demonstration at 10 s.

## Change the buttons later

Open `Tiles/menu.txt` on the card in any text editor. One tile name per line:
`music`, `audiobooks`, `books`, `read_along`, `flappy_bird`, `gearboy`,
`streaming`, `wireless`, `more`, `dac`, `file_explorer`, `metronome`, `settings`.
Restart the player. The word `full` alone restores the normal six tiles.

Change a tile's picture: put `Tiles/<tile name>.png` (or `.jpg`) on the card.

## Where Settings went

On a short menu there is no Settings tile. At the very bottom of the menu is
a small grey word, **Settings**. **Press and hold it for about a second** and
Settings opens; a quick tap only shows "Hold to open Settings". That keeps the
firmware update and the Wi-Fi out of a small finger's way.

To put the Settings tile back, add the line `settings` to `Tiles/menu.txt`
and restart.

## Build the firmware (Linux)

    sudo apt install build-essential git pkg-config p7zip-full squashfs-tools \
        genisoimage texinfo automake libtool-bin autoconf gawk bison flex \
        libgmp-dev libmpfr-dev libmpc-dev gtk-doc-tools autopoint gettext
    cd sonix-player && make target -j2      # first run builds the toolchain: long
    cp sonix_player sonix_launch ../sonix-packer/
    # put HiBy's stock R1 firmware (v2.0 r1.upt, from HiBy's support page) in
    # sonix-packer/ under the name r1_original.upt, then:
    cd ../sonix-packer && ./sonix_firmware_packer.sh

The result is `sonix-packer/r1.upt`. Keep the stock file somewhere safe: it is
the way back.

**The size check matters.** The R1 has room for a system image of at most
47,185,920 bytes. The packer prints `rootfs.squashfs: N bytes ... (max
47185920)` and stops if it is over. A file that is over does not fail loudly
on the player: the update screen's second bar simply never moves, and the
player comes back on its old firmware (see below). Our builds come out around
43 to 44 million bytes; if one creeps up, rebuild on the current upstream
SonixOS, whose packer strips the unneeded stock files.

## Flash a player

1. Charge it above 30%. Copy `r1.upt` to the root of the card, card into the
   player. Only ever `r1.upt` on an R1: the update does not check the model.
2. A new player on HiBy's own firmware: System (the 5th tile) > Firmware
   update > TF card upgrade. Already on Sonix: hold the Settings word, then
   System > Update firmware > From SD card. It says "Upgrading...", then
   "Succeeded", and restarts. Two or three minutes.
3. After it restarts, hold the Settings word and set: Appearance > Tiles >
   Artwork, Appearance > Boot logo > their name, Screen > Screensaver >
   pictures. (A firmware update can reset these.)

Known-good files kept on the laptop, `Downloads\kids-build`,
`Downloads\sonixos-official` and `Downloads\hiby-stock-r1`: our build, the
official SonixOS, and HiBy's stock 2.0 (MD5 c9577de224859fc76272ca340ed6eb82).

## If something goes wrong

- **Player looks dead, nothing on the screen, not even on the charger:** hold
  Power for 15 seconds, let go, then hold Power for 8 seconds. It wakes up.
  (Two of our four R1s arrived like this. It is a hung controller, not a dead
  battery.) Charge only on a plain 5 V USB-A brick, never a phone fast charger.
- **Wrong language picked by accident:** on stock HiBy, System is the 5th
  tile and Language is the first line in it. On Sonix: hold the Settings
  word; Language is under Appearance.
- **Update screen stuck, second bar never moves (20 minutes or more):** the
  file is too big (see the size check). Hold Power 15 seconds, take the card
  out, hold Power 8 seconds: the player boots its old firmware, nothing was
  written. Put a file that fits on the card and try again.
- **Player will not boot at all after a flash:** card in with a good
  `r1.upt` on it, player off, hold Play/Pause and Power together until it
  turns on. It flashes the card's file by itself (HiBy's own rescue).
- **Player misbehaves after a flash:** flash the stock HiBy `r1.upt` the same
  way, then Sonix again.
- **Menu shows plain icons, not the cats or their photo:** Settings >
  Appearance > Tiles > Artwork.
- **Wrong menu:** put `full` in `Tiles/menu.txt` and restart.
- **A picture does not show:** screensaver pictures must be baseline JPEG, at
  most 480 x 800. `card_kit.py` makes them that way.
