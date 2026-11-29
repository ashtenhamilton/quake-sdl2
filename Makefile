# Quake, built for this machine, in a window, through SDL2.
# Both of id's renderers are built, each as its own program:
#   build/quake-gl         id's OpenGL renderer
#   build/quake-software   id's software renderer
#
#   make                build both
#   make run            play the OpenGL one   (ARGS="+map e1m1" to pass arguments)
#   make run-software   play the software one
#   make clean
#
# The game's data is not kept here: put pak0.pak and pak1.pak at the top of
# this folder before running.

CC      ?= gcc
SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS   := $(shell pkg-config --libs sdl2)

# id's code is 1996 C: it leans on globals shared between files without
# "extern" (-fcommon) and on reading one type through another
# (-fno-strict-aliasing). A call to a function that was never declared is
# made an error, because on a 64-bit machine it passes the wrong thing.
CFLAGS  := -O2 -g -fcommon -fno-strict-aliasing -fwrapv \
           -Werror=implicit-function-declaration $(SDL_CFLAGS)

# Files that belong to one renderer only. Everything else is shared, but is
# compiled once for each program, because id's headers differ between them.
GL_ONLY   := gl_draw gl_mesh gl_model gl_refrag gl_rlight gl_rmain gl_rmisc \
             gl_rsurf gl_screen gl_test gl_warp gl_waterwarp vid_sdl_gl
SOFT_ONLY := draw d_edge d_fill d_init d_modech d_part d_polyse d_scan d_sky \
             d_sprite d_surf d_vars d_zpoint model nonintel r_aclip r_alias \
             r_bsp r_light r_draw r_efrag r_edge r_misc r_main r_sky r_sprite \
             r_surf r_vars screen vid_sdl_soft

ALL    := $(basename $(notdir $(wildcard engine/*.c)))
SHARED := $(filter-out $(GL_ONLY) $(SOFT_ONLY),$(ALL))
HDR    := $(wildcard engine/*.h) engine/progdefs.q1

GL_OBJ   := $(patsubst %,build/gl/%.o,$(SHARED) $(GL_ONLY))
SOFT_OBJ := $(patsubst %,build/soft/%.o,$(SHARED) $(SOFT_ONLY))

all: build/quake-gl build/quake-software

build/quake-gl: $(GL_OBJ)
	$(CC) $(GL_OBJ) $(SDL_LIBS) -lGL -lm -o $@

build/quake-software: $(SOFT_OBJ)
	$(CC) $(SOFT_OBJ) $(SDL_LIBS) -lm -o $@

build/gl/%.o: engine/%.c $(HDR) | build/gl
	$(CC) $(CFLAGS) -DGLQUAKE -c $< -o $@

build/soft/%.o: engine/%.c $(HDR) | build/soft
	$(CC) $(CFLAGS) -c $< -o $@

build/gl build/soft:
	mkdir -p $@

# Quake looks for its data in <basedir>/id1. The two pak files stay where
# they are; run/id1 points at them and holds what the game writes.
run/id1:
	mkdir -p run/id1
	ln -sf ../../pak0.pak run/id1/pak0.pak
	ln -sf ../../pak1.pak run/id1/pak1.pak

run: build/quake-gl run/id1
	./build/quake-gl -basedir run $(ARGS)

run-software: build/quake-software run/id1
	./build/quake-software -basedir run $(ARGS)

clean:
	rm -rf build

.PHONY: all run run-software clean
