CC     = gcc
CFLAGS = -std=gnu11 -O2 -Wall -Wextra $(shell pkg-config --cflags glfw3 gl)
LDLIBS = $(shell pkg-config --libs glfw3 gl) -lm
BINDIR = $(HOME)/.local/bin
BINS   = optical-illusion optical-illusion-preview
DEPS   = main.c render.h shaders.h Makefile

all: $(BINS)

optical-illusion: $(DEPS)
	$(CC) $(CFLAGS) main.c -o $@ $(LDLIBS)

optical-illusion-preview: $(DEPS) release/art.raw
	$(CC) $(CFLAGS) -DPREVIEW=1 main.c -o $@ $(LDLIBS)

# Also writes release/art.png, to look at.
release/art.raw: release/make_art.py
	cd release && python3 make_art.py

# Only the preview is linked (a symlink, so a plain `make` updates it). The
# `optical-illusion` command is the frozen copy from laptop-version/.
install: all
	ln -sfn $(CURDIR)/optical-illusion-preview $(BINDIR)/optical-illusion-preview

# The video to post. Never has the ghosting fix: export.py draws its own frames.
video: release/art.raw
	cd release && python3 export.py

clean:
	rm -f $(BINS)

.PHONY: all install video clean
