# maneuver_render (turn animation)

The animated turn arrow for the cockpit turn box and the head-up display: a small 3D junction
with the route arrow, which fills as the turn comes closer.

## Origin and licence

The renderer is **luka-dev's `maneuver_render`** from
[luka-dev/mib2q-carplay-rgi](https://github.com/luka-dev/mib2q-carplay-rgi), commit `20c94f51`,
Copyright (c) 2026 LuKa (@LuKa_dev), GPL-3.0-or-later ([COPYING](COPYING)). Only the renderer is
taken, not the rest of that project. Not taken: its fonts (`resources/fonts/`, Audi's), its flag
pictures (origin unclear), its MIB2 High window code (`platform_qnx.c`, `common/cluster_surface.c`),
its test harness and tools. Nothing comes from fifthBro's packages.

Changes in this fork (Copyright (c) 2026 CrEaK, GPL-3.0-or-later):

| File | Change |
|---|---|
| `mh2p/platform_mh2p.c` | New: Screen window and EGL on the MH2p (QNX 6.6, Tegra), window ID from `CR_WINDOW_ID` |
| `mh2p/screen_min.h`, `mh2p/screen_stub.c` | New: the Screen calls used, and a link-only stand-in for `libscreen.so.1` |
| `mh2p/box_output.c`, `mh2p/box_compose.c` | New: output into Audi's cockpit turn box (`CR_BOX=1`): window "20" in the box format, Audi's box mirrored while no turn is shown; waits for Audi's window first (`CR_BOX_WAIT`) |
| `mh2p/turn_anim.sh` | New: keeps the renderer running on the unit (started at boot, `turn_animation` in settings.txt) |
| `mh2p/screen_probe.c`, `mh2p/box_test.c` | New: test programs of stage 2 (windows on the unit, the box format), not shipped |
| `mh2p/gl_loader.c` (from `gen_gl_loader.py`) | New: GLES2 functions through `eglGetProcAddress`, as the cluster daemon loads GL |
| `mh2p/qnx65_cxx_compat.h` | New: `std::isfinite` for the QNX 6.5 headers in C++11 |
| `mh2p/maneuver_demo.c` | New: test driver, plays turns and saves pictures |
| `mh2p/make_flag.py` | New: our own destination flag (`flag_atlas.rgba`, 14 frames 128×128 RGBA) |
| `mh2p/text.c`, `mh2p/text.h` | New: one line of text (the distance to the turn), command `CMD_TEXT` (0x10) |
| `mh2p/font_atlas.h` (from `mh2p/font/make_font_atlas.c`) | New: printable ASCII of Barlow Medium at 40 px as a coverage atlas; Barlow is © 2017 The Barlow Project Authors, SIL Open Font License 1.1 (`mh2p/font/OFL.txt`) |
| `arrow_progress.h` | The fill filter's speed can be set (`omega`, 0 = the usual 16); a timed sweep (eased in and out, ends exactly at its target) for `--sweep` |
| `render.c`, `render.h` | `--view=zoom,x,y`: the finished scene scaled and moved in clip space (a taller window draws the scene larger) |
| `main.c` | `--sweep`: the arrow fills once, to its head, when the picture comes and for every new turn (about 1.2 s), and no longer follows the distance; `--bar`: Audi's bar next to its junction picture, drawn as plain boxes with the measures from the navigation's configuration and pictures (16 boxes of 14x5, 8 apart, lit from the top in the route's blue, the rest RGB 100/100/100, at x 260, y 90 of our picture, which now starts at row 0 of the box like Audi's), in a strip of its own; `--header`: Audi's distance header (rows 0 to 44 RGB 27/31/31, row 45 RGB 80/88/89, from the navigation's configuration and its background picture), the sender's distance centred in it; `--size=WxH` and `--flag=` options; flag path set at build time; `CMD_TEXT`, cleared by `CMD_CLEAR`; on the MH2p the box shows the turn until `CMD_CLEAR`, and the idle loop polls at 20 Hz while mirroring |
| `platform.h` | `platform_box_set_active`, `platform_box_mirroring` (MH2p only) |
| `render.c`, `render.h` | Program cache directory set at build time (`/tmp/maneuver_render_glpc`); a hook after the window blit for the text |
| `Makefile`, `build.sh` | New: macOS preview build and MH2p build |

## Build

```sh
src/maneuver_render/build.sh   # MH2p, Docker image qnx65-armv7-toolchain:4.9
make -C src/maneuver_render mac  # macOS preview (Homebrew glfw)
```

`build.sh` puts `maneuver_render`, `maneuver_demo`, `flag_atlas.rgba` and the licence files
(`COPYING`, `FONT-OFL.txt`, `NOTICE.txt`) into `modkit/Mods/ClusterIntegration/Update/maneuver_render/`.
The installer does not install them yet.

The text atlas is generated on a Mac with FreeType and checked in:
`cc mh2p/font/make_font_atlas.c -o /tmp/mfa $(freetype-config --cflags --libs) && /tmp/mfa Barlow-Medium.ttf 40 > mh2p/font_atlas.h`
(`Barlow-Medium.ttf` from google/fonts, `ofl/barlow/`, sha256 `f8906f762cb73dca…`).

## Run

`maneuver_render` connects to 127.0.0.1:19800 and draws what it is told (48-byte packets,
`protocol.h`). `maneuver_demo` listens there and plays a test set.

```sh
./maneuver_demo --snap --layout=box &
./maneuver_render --size=294x160 --flag=./flag_atlas.rgba
```

The distance text is whatever the sender formats (`"in 300 m"`, `"2,3 km"`), with its position and
size in window pixels (`mh2p/text.h`); `--layout=hud` with `--size=480x240` shows the head-up
variant.

Without `CR_WINDOW_ID` there is no window: the renderer draws into an offscreen EGL pbuffer and
the pictures (`snap_*.ppm`) prove the drawing. (An invisible window does not do: the compositor
never takes its buffers back and the second `eglSwapBuffers` blocks.)

In the cockpit turn box:

```sh
./maneuver_demo --layout=box --gap=6 &
CR_BOX=1 ./maneuver_render --size=294x195 --flag=./flag_atlas.rgba
```

The renderer still draws offscreen. `mh2p/box_output.c` copies each frame into Screen window "20" in
the format of Audi's box, with the annotation from Audi's `libarcore.so` (loaded from the unit). It
holds that window as long as it runs. After `CMD_CLEAR` (no turn near) it copies Audi's own window
"20" into it instead, read through a window manager context. When the renderer ends, the box stays
grey until a renderer runs again (or the MMI restarts); `mh2p/turn_anim.sh` starts it again. The
sender on the unit is `nav/TurnAnimation` in the Audi JAR.
