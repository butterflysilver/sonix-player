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

## Change the buttons later

Open `Tiles/menu.txt` on the card in any text editor. One tile name per line:
`music`, `audiobooks`, `books`, `flappy_bird`, `gearboy`, `streaming`,
`wireless`, `more`, `dac`, `file_explorer`, `metronome`, `settings`.
Settings is always added. Restart the player. The word `full` alone restores
the normal six tiles.

Change a tile's picture: put `Tiles/<tile name>.png` (or `.jpg`) on the card.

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

## Flash a player

1. Charge it above 30%. Copy `r1.upt` to the root of the card, card into the
   player. Only ever `r1.upt` on an R1: the update does not check the model.
2. A new player on HiBy's own firmware: use its firmware update from the
   microSD card. Already on Sonix: Settings > System > Update firmware >
   From SD card. It says "Upgrading...", then "Succeeded", and restarts.
3. After it restarts: Settings > Appearance > Tiles > Artwork, then
   Settings > Appearance > Boot logo > pick their name, then
   Settings > Screen > Screensaver > pictures.

## If something goes wrong

- Wrong menu or no Settings tile visible: Settings is always the last tile;
  scroll down. Or put `full` in `Tiles/menu.txt` and restart.
- Player misbehaves after a flash: flash the stock HiBy `r1.upt` the same way.
- A picture does not show: screensaver pictures must be baseline JPEG, at most
  480 x 800. `card_kit.py` makes them that way.
