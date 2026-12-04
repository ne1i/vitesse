CFLAGS ?= -O2 -Wall -Wextra -Wno-missing-field-initializers
LIBS = $(shell pkg-config --cflags --libs raylib) -lm

vitesse: main.c $(wildcard src/*.c) rider_model.h $(wildcard assets/*)
	$(CC) $(CFLAGS) -o $@ main.c $(LIBS)

run: vitesse
	./vitesse

clean:
	rm -f vitesse

.PHONY: run clean

# tests headless (aucune fenêtre) ; HOME et XDG_DATA_HOME temporaires : rien n'est écrit chez l'utilisateur
test:
	@d=$$(mktemp -d /tmp/vitesse-test.XXXXXX) && \
	$(CC) $(CFLAGS) -o $$d/level_test tests/level_test.c $(LIBS) && \
	HOME=$$d XDG_DATA_HOME=$$d/data $$d/level_test; r=$$?; rm -rf $$d; exit $$r

.PHONY: test

# exécutables à distribuer : Linux portable (glibc >= 2.34) + Windows (.exe autonome)
dist:
	mkdir -p dist
	install -m755 $$(nix build path:.#portable --no-link --print-out-paths)/bin/vitesse-linux-x86_64 dist/
	install -m755 $$(nix build path:.#windows --no-link --print-out-paths)/bin/vitesse.exe dist/

.PHONY: dist
