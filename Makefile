CFLAGS ?= -O2 -Wall -Wextra -Wno-missing-field-initializers
LIBS = $(shell pkg-config --cflags --libs raylib) -lm

vitesse: main.c $(wildcard src/*.c) rider_model.h $(wildcard assets/*)
	$(CC) $(CFLAGS) -o $@ main.c $(LIBS)

run: vitesse
	./vitesse

clean:
	rm -f vitesse

.PHONY: run clean

# exécutables à distribuer : Linux portable (glibc >= 2.34) + Windows (.exe autonome)
dist:
	mkdir -p dist
	install -m755 $$(nix build path:.#portable --no-link --print-out-paths)/bin/vitesse-linux-x86_64 dist/
	install -m755 $$(nix build path:.#windows --no-link --print-out-paths)/bin/vitesse.exe dist/

.PHONY: dist
