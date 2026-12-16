# Optical illusion: laptop version

The strongest version, for showing people in person. Hold still and it looks flat
grey; move your head, your eyes or the laptop and it breaks up into noise. Esc
quits. There are no other controls.

**Photosensitive epilepsy:** this is full contrast, with big cells, and it is not
safe for photosensitive people. Ask before showing anyone. It is worse on a slower
display: each cell flickers at half the refresh rate (72 Hz on a 144 Hz display,
30 Hz on a 60 Hz one).

Settings, fixed at the top of `main.c`: 23 px cells, 2-frame loop, white on black.
Tuned on a 16" 1920x1200 laptop at 144 Hz.

## Run

    ./optical-illusion

The committed binary is for x86-64 Linux with glibc 2.34 or newer (Ubuntu 22.04,
Debian 12, Fedora 35 and later), on X11, or Wayland with XWayland. It needs only
libGL and libX11, and OpenGL 3.3.

    make install    # copies it to ~/.local/bin

To rebuild: `touch main.c && make`. On Debian/Ubuntu that needs
`gcc make libx11-dev libgl-dev`.

## Browser version

`optical-illusion.html` is the same thing in one self-contained page: open it from
disk in a browser with WebGL 2. It shows the frame rate the browser really manages
before you start, and how the run went when you leave with Esc. It can only go as
fast as the browser draws, and a late frame shows up as a flash, so prefer the
binary where it runs.

## If it flickers hard

It draws one step per screen refresh and never changes the display mode, so set the
display to its top rate first. Check the rate in `xrandr`, but don't trust it
completely: on the original laptop (amdgpu) X once reported 144 Hz while the panel
was really at 60. Switching the screen off and on fixed that:

    xset dpms force off; sleep 2; xset dpms force on

## Ghosts

LCDs flip each pixel's drive polarity every refresh, so in a 2-frame loop a cell is
always lit on the same polarity. After a few minutes that can leave a ghost of the
pattern on the screen. It fades by itself; keep sessions short and let it fade.
