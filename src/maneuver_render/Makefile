# maneuver_render for mh2p-cluster: luka-dev's turn arrow renderer (GPL-3.0-or-later),
# built for the Audi MH2p (QNX, run through build.sh in the QNX 6.5 ARMv7 toolchain
# image) or for macOS (GLFW + OpenGL 2.1) to look at it without a car.
#
#   make mac          macOS preview build      -> out/mac/maneuver_render, out/mac/maneuver_demo
#   make mh2p         MH2p build (inside the toolchain image, see build.sh)
#
# Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.

C_SRC     = main.c render.c maneuver.c route_path.c server.c
SCENE_SRC = scene/scene.cpp scene/geometry.cpp scene/layout.cpp scene/lane_panel.cpp
DEMO_SRC  = mh2p/maneuver_demo.c
COMMON    = -O2 -Wall -Icommon -Imh2p -I.

.PHONY: mac mh2p probe boxtest composetest boxastest boxstarttest clean

# ---- macOS preview -------------------------------------------------------
MAC_OUT  = out/mac
MAC_DEFS = -DPLATFORM_MACOS
MAC_INC  = -I/opt/homebrew/include
MAC_LIBS = -L/opt/homebrew/lib -lglfw -framework OpenGL -lm

mac: $(MAC_OUT)/maneuver_render $(MAC_OUT)/maneuver_demo

$(MAC_OUT)/maneuver_render: $(C_SRC) platform_macos.c mh2p/text.c $(SCENE_SRC) $(wildcard *.h scene/*.h scene/*.hpp common/*.h mh2p/*.h)
	@mkdir -p $(MAC_OUT)/obj/scene $(MAC_OUT)/obj/mh2p
	for f in $(C_SRC) platform_macos.c mh2p/text.c; do \
	  cc $(COMMON) -std=c99 $(MAC_DEFS) $(MAC_INC) -c $$f -o $(MAC_OUT)/obj/$${f%.c}.o || exit 1; done
	for f in $(SCENE_SRC); do \
	  c++ $(COMMON) -std=c++11 -fno-exceptions -fno-rtti $(MAC_DEFS) $(MAC_INC) -c $$f -o $(MAC_OUT)/obj/$${f%.cpp}.o || exit 1; done
	cc $(MAC_OUT)/obj/*.o $(MAC_OUT)/obj/mh2p/*.o $(MAC_OUT)/obj/scene/*.o -o $@ $(MAC_LIBS)

$(MAC_OUT)/maneuver_demo: $(DEMO_SRC) protocol.h mh2p/text.h
	@mkdir -p $(MAC_OUT)
	cc $(COMMON) -std=c99 $(DEMO_SRC) -o $@

# ---- MH2p (QNX 6.6 runs the QNX 6.5 ARMv7 binaries) ----------------------
QCC      = arm-unknown-nto-qnx6.5.0eabi-gcc
QCXX     = arm-unknown-nto-qnx6.5.0eabi-g++
MH2P_OUT = out/mh2p
MH2P_DEFS = -DPLATFORM_QNX -DPLATFORM_MH2P \
            -DGLPC_DIR='"/tmp/maneuver_render_glpc"' \
            -DFLAG_ATLAS_PRODUCTION_PATH='"/eso/bin/apps/cluster/flag_atlas.rgba"'

# QNX 6.5 headers with GCC 4.9 in C++11: no Dinkum C++ inlines, C99 math
# visible, std::isfinite from qnx65_cxx_compat.h (luka-dev also builds with
# -D_NO_CPP_INLINES). The scene code needs no exceptions, RTTI or libstdc++.
MH2P_CXX = -std=gnu++11 -D_NO_CPP_INLINES -D_HAS_C9X=1 -include mh2p/qnx65_cxx_compat.h \
           -fno-exceptions -fno-rtti -fno-threadsafe-statics

mh2p: $(MH2P_OUT)/maneuver_render $(MH2P_OUT)/maneuver_demo

# libscreen.so.1 exists on the unit (the cluster daemon links it) but not in the
# toolchain image: link against a stub with the same soname, never shipped.
$(MH2P_OUT)/stub/libscreen.so: mh2p/screen_stub.c mh2p/screen_min.h
	@mkdir -p $(MH2P_OUT)/stub
	$(QCC) -shared -fPIC -Imh2p -Wl,-soname,libscreen.so.1 mh2p/screen_stub.c -o $@

MH2P_C_SRC = mh2p/platform_mh2p.c mh2p/gl_loader.c mh2p/text.c mh2p/box_output.c mh2p/box_compose.c mh2p/hud_output.c mh2p/hud_compose.c

$(MH2P_OUT)/maneuver_render: $(C_SRC) $(MH2P_C_SRC) $(SCENE_SRC) $(MH2P_OUT)/stub/libscreen.so $(wildcard *.h scene/*.h scene/*.hpp common/*.h mh2p/*.h)
	@mkdir -p $(MH2P_OUT)/obj/scene $(MH2P_OUT)/obj/mh2p
	for f in $(C_SRC) $(MH2P_C_SRC); do \
	  $(QCC) $(COMMON) -std=gnu99 $(MH2P_DEFS) -c $$f -o $(MH2P_OUT)/obj/$${f%.c}.o || exit 1; done
	for f in $(SCENE_SRC); do \
	  $(QCXX) $(COMMON) $(MH2P_CXX) $(MH2P_DEFS) -c $$f -o $(MH2P_OUT)/obj/$${f%.cpp}.o || exit 1; done
	$(QCC) $(MH2P_OUT)/obj/*.o $(MH2P_OUT)/obj/mh2p/*.o $(MH2P_OUT)/obj/scene/*.o -o $@ \
	  -L$(MH2P_OUT)/stub -lscreen -lEGL -lsocket -lm

# Read-only probe of displays and windows on the unit (stage 2b), not shipped.
probe: $(MH2P_OUT)/screen_probe
$(MH2P_OUT)/screen_probe: mh2p/screen_probe.c mh2p/screen_min.h $(MH2P_OUT)/stub/libscreen.so
	$(QCC) $(COMMON) -std=gnu99 mh2p/screen_probe.c -o $@ -L$(MH2P_OUT)/stub -lscreen

# Stage 2c test: picture in the format of Audi's box as window "20", with the
# annotation from the unit's libarcore.so (dlopen at run time), not shipped.
boxtest: $(MH2P_OUT)/box_test
$(MH2P_OUT)/box_test: mh2p/box_test.c mh2p/screen_min.h $(MH2P_OUT)/stub/libscreen.so
	$(QCC) $(COMMON) -std=gnu99 mh2p/box_test.c -o $@ -L$(MH2P_OUT)/stub -lscreen -lEGL

$(MH2P_OUT)/maneuver_demo: $(DEMO_SRC) protocol.h mh2p/text.h
	@mkdir -p $(MH2P_OUT)
	$(QCC) $(COMMON) -std=gnu99 $(DEMO_SRC) -o $@ -lsocket

# ---- the box's picture format, on the build machine (no Screen, no GL) ----
composetest: mh2p/box_compose_test.c mh2p/box_compose.c mh2p/box_compose.h
	@mkdir -p out
	cc -std=c99 -Wall -Wextra -Imh2p mh2p/box_compose_test.c mh2p/box_compose.c -o out/box_compose_test
	out/box_compose_test

# ---- box_output.c on the Asian firmware (CR_BOX_AS=1), against a fake Screen ----
boxastest: mh2p/box_output_as_test.c mh2p/box_as_fake.c mh2p/box_output.c mh2p/box_compose.c mh2p/box_compose.h mh2p/box_output.h
	@mkdir -p out
	cc -std=gnu99 -Wall -Wextra -DPLATFORM_MH2P -Imh2p -Icommon mh2p/box_output_as_test.c mh2p/box_as_fake.c \
	  mh2p/box_output.c mh2p/box_compose.c -o out/box_output_as_test
	out/box_output_as_test 2>out/box_output_as_test.log
	BOX_AS_FAKE=renamed out/box_output_as_test 2>out/box_output_as_test_renamed.log
	BOX_AS_FAKE=annot out/box_output_as_test 2>out/box_output_as_test_annot.log

# box_output.c and hud_output.c at the start: Audi's windows made at an unlucky moment (on the build machine)
boxstarttest: mh2p/box_output_start_test.c mh2p/box_output.c mh2p/hud_output.c mh2p/box_compose.c mh2p/hud_compose.c
	@mkdir -p out
	cc -std=gnu99 -Wall -Wextra -DPLATFORM_MH2P -Imh2p -Icommon mh2p/box_output_start_test.c \
	  mh2p/box_output.c mh2p/hud_output.c mh2p/box_compose.c mh2p/hud_compose.c -o out/box_output_start_test
	@r=0; for c in gap hudgap hudfirst silent late again nohud; do \
	  out/box_output_start_test $$c 2>out/box_output_start_test_$$c.log || r=1; done; exit $$r

clean:
	rm -rf out
