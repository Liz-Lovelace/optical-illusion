# optical-illusion

Noise that looks like a flat colour while you hold still, and breaks up when you
move your head, your eyes or the screen.

Each cell is lit in exactly 1 of N consecutive frames, at a fixed random offset.
Over one cycle all cells emit the same light, so a still eye averages them to a
flat field. If the image moves across the retina during the cycle, the frames no
longer line up, and some spots get light twice while others get none.

`source.mp4` does the same with N = 3 at 60 fps, 12 px cells and low contrast.
(Its hidden "YES" is cells that stay constantly on or off; the "NO" you get in a
screenshot is a hatching overlay.)

## Use

- `laptop-version/`: frozen, non-interactive copy with the final settings for
  showing people in person. The `optical-illusion` command is this one.
- `web/`: the browser version to share. `index.html` has the page, timing and
  ghosting protection (`GHOST_LIMIT`, 0 turns it off); `art.js` has the drawings and
  base patterns. It shows the cat; add
  `?skull` or `?ideas` to the address for the others. While it runs, 1-4 switch the
  base pattern.
  `python3 serve.py` puts it on the local network, for testing on a phone.
- `optical-illusion-preview`: the square for social media, a quarter of the
  display wide, with the display at 60 Hz. The picture and its text are
  drawn by `release/make_art.py`.
  `make install` links it into `~/.local/bin`.
- `./optical-illusion` (in this folder, after `make`): the tunable fullscreen
  version, at the display's top refresh rate.

| Key | Tunable version | In preview |
|---|---|---|
| Esc | quit and save settings | yes |
| = / - | contrast | yes |
| Up / Down | cell size | |
| Right / Left | frames per cycle (N) | |
| 1-9 | refreshes to hold each step (slower) | |
| C | colour | |
| Space | freeze on one frame | |
| F | flash the whole screen, same timing but no cells | |
| G | flat grey, for spotting ghosts | |
| Backspace | reset to defaults | |

Settings are saved on quit to `~/.config/<command>.conf`, along with the measured
frame rate, late frames, and the display's refresh rate before and after.

## Ghosts of old patterns

LCDs alternate drive polarity every refresh. With an even cycle length (such as
N = 2) a cell can end up lit only on one polarity, and the resulting DC bias
leaves a temporary ghost (image retention) that fades by itself. Odd cycles
balance out and don't do this.

On even cycles the app inserts one refresh of the pattern's average colour every
2 s to cancel the bias. This is for testing only: set `ANTI_GHOST` to 0 in
`main.c`, and leave the trick out of any video export or web version.

To check for a ghost, press G: anything still visible is in the panel or your
eyes, not drawn.
