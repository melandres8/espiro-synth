# Espiro

Pocket synth for the **M5Stack Cardputer-Adv**. Notes glide into each other, and every key draws its own spirograph on the screen.

https://github.com/user-attachments/assets/b5713e2b-debe-4983-a862-4394c9a09f9e

[Download the video with sound](docs/espiro.mp4?raw=true) (40 seconds, 8 MB). It is a simulation: the device is a 3D model, but the screen and the sound come from Espiro's code. The song was recorded in layers: the bass, the chords and the drums are Espiro sounds too, mixed on a computer.

- 24 factory sounds and 8 slots to make your own
- WAV loading from the microSD card
- Four glide settings and automatic harmony with two or three voices
- Effects when you tilt the device
- Editor for one melody of up to 128 notes, which saves itself

## Install

Download the files from [Releases](https://github.com/melandres8/espiro-synth/releases).

### With M5Launcher (recommended)

1. Copy `Espiro.bin` to the `/apps/` folder of a FAT32 microSD card.
2. Turn the Cardputer on, press a key to open the [Launcher](https://github.com/bmorcelli/Launcher) menu and go to `SD`, `apps`, `Espiro`, `Install`.

No card reader? In Launcher, open `WUI`, connect it to your Wi-Fi and open `http://launcher.local` on your computer. Log in with the user and password shown on the Cardputer's screen, upload `Espiro.bin` to the `apps` folder and continue from step 2.

### Over USB, without Launcher

> **Warning:** this replaces everything installed on the device, Launcher included, and erases saved settings. Back up the memory first.

You need [uv](https://docs.astral.sh/uv/). Replace `PORT` with yours (`/dev/cu.usbmodem…` on a Mac, `/dev/ttyACM0` on Linux, `COM3` on Windows).

First, the backup:

```sh
uvx esptool --chip esp32s3 --port PORT read-flash 0 0x800000 backup.bin
```

Go on only if it finished without errors and `backup.bin` is 8,388,608 bytes. Keep that file private: it can hold your Wi-Fi password and other keys saved on the device.

Then install Espiro:

```sh
uvx esptool --chip esp32s3 --port PORT write-flash 0x0 Espiro-USB-full.bin
```

To go back to what you had:

```sh
uvx esptool --chip esp32s3 --port PORT write-flash 0x0 backup.bin
```

If the port does not show up, turn the Cardputer off, hold `G0` and plug the cable in. If Espiro does not start after installing, turn the Cardputer off and on without holding `G0`.

## Keys

| Key | What it does |
|---|---|
| `A S D F G H J K L` | Natural notes, starting at C |
| `W E T Y U O P` | Sharps |
| `1` to `8` | Pick a sound from the bank |
| `,` `/` | Previous and next sound |
| `B` | Next bank |
| `Z` `X` | Octave down and up |
| `-` `=` | Volume |
| `;` `.` | Brightness of the sound |
| `Q` | Glide: off, short, medium, long. With glide off you can play chords |
| `M` | Harmony: off, duo, trio |
| `V` | Tilt effects on or off |
| `R` | Make or edit a sound |
| `Space` | Play or stop the melody |
| `Enter` | Open or close the melody editor |

**In the melody editor:** play to write. `N` rest, `,` `/` move the cursor, `;` `.` note length, `9` `0` tempo, `Del` delete, `C` twice to clear it all.

**In the sound editor:** `;` `.` pick a setting, `,` `/` change it, `Enter` load a WAV, `C` twice to delete the sound, `R` save and close. Editing a factory sound makes a copy in bank 4.

## Use your own WAVs

- Put them in `/sounds` or in the root of the microSD card. Up to 32 are listed, with names shorter than 55 characters.
- PCM, 8, 16 or 24 bit, mono or stereo.
- They are meant for short sounds. A 44.1 kHz WAV fits whole up to about 3 seconds, or less if memory is short. If it is longer, only the first 1.5 seconds are loaded.
- Leave the card in: the WAV is read again when you pick the sound.

## Compatibility

Made for the Cardputer-Adv. It is not tested on the original Cardputer or the v1.1, and without a motion sensor there are no tilt effects.

## Build

With [PlatformIO](https://platformio.org/):

```sh
pio run               # build
pio run -t upload     # install over USB; this also replaces what is on the device
```

## Credits and licence

Espiro's code is under the [MIT](LICENSE) licence. The libraries in the firmware have their own: see [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

The idea of playing gliding notes on a Cardputer comes from [GLIDE](https://github.com/CHARL3X/GLIDE-Synth-Cardputer-ADV), by CHARL3X. Espiro is an independent project: it has none of its code or sounds, and no connection with its author.
