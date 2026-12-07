FORMULA ?= formula
FORMULA_FLAGS ?=
ELF_INTERPRETER ?= $(or $(VITESSE_ELF_INTERPRETER),$(if $(NIX_CC),$(shell cat "$(NIX_CC)/nix-support/dynamic-linker" 2>/dev/null)),/lib64/ld-linux-x86-64.so.2)
RAYLIB_LIB ?= $(or $(VITESSE_RAYLIB_LIB),$(shell pkg-config --variable=libdir raylib 2>/dev/null))

BUILD_DEFINES = -D ELF_INTERPRETER="$(ELF_INTERPRETER)" -D RAYLIB_LIB="$(RAYLIB_LIB)"
SOURCES = build.fm $(wildcard src/raylib/*.fm) $(wildcard src/game/*.fm) $(wildcard assets/*) $(wildcard assets/models/*)

vitesse: $(SOURCES)
	@mkdir -p build
	$(FORMULA) $(FORMULA_FLAGS) --out build build build.fm $(BUILD_DEFINES)
	cp build/vitesse $@

release: $(SOURCES)
	@mkdir -p build
	$(FORMULA) --release $(FORMULA_FLAGS) --out build build build.fm $(BUILD_DEFINES)
	cp build/vitesse vitesse

check:
	$(FORMULA) check src/raylib
	$(FORMULA) check src/game
	$(FORMULA) check tests
	$(FORMULA) check tools/gen_assets.fm

assets:
	$(FORMULA) run tools/gen_assets.fm

run: vitesse
	./vitesse

clean:
	rm -rf vitesse build

# tests headless (aucune fenêtre) ; HOME et XDG_DATA_HOME temporaires : rien n'est écrit chez l'utilisateur
test: $(SOURCES) $(wildcard tests/*.fm)
	@d=$$(mktemp -d /tmp/vitesse-test.XXXXXX) && \
	$(FORMULA) $(FORMULA_FLAGS) --out "$$d" build build.fm -D TARGET=test $(BUILD_DEFINES) && \
	HOME="$$d" XDG_DATA_HOME="$$d/data" "$$d/level_test"; r=$$?; rm -rf "$$d"; exit $$r

# exécutables à distribuer : Linux portable + Windows (.exe et archive .zip autonome)
dist:
	mkdir -p dist
	install -m755 $$(nix build path:.#portable --no-link --print-out-paths)/bin/vitesse-linux-x86_64 dist/
	install -m755 $$(nix build path:.#windows --no-link --print-out-paths)/bin/vitesse.exe dist/
	install -m644 $$(nix build path:.#windows-zip --no-link --print-out-paths)/vitesse-windows-x86_64.zip dist/

.PHONY: release check assets run clean test dist
