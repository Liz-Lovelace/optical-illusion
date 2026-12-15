BINDIR = $(HOME)/.local/bin

optical-illusion: main.c
	$(CC) -std=gnu11 -O2 -Wall -Wextra -s $< -o $@ -lGL -lX11

# A real copy, so the command keeps working if this folder moves or changes.
install: optical-illusion
	mkdir -p $(BINDIR)
	rm -f $(BINDIR)/optical-illusion
	cp optical-illusion $(BINDIR)/optical-illusion

.PHONY: install
