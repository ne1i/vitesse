{
  description = "VITESSE — descente à grande vitesse, précision et boost.";

  inputs = {
    nixpkgs.url = "https://flakehub.com/f/NixOS/nixpkgs/0.1";
    formula = {
      url = "github:sachahjkl/formula";
      inputs.nixpkgs.follows = "nixpkgs";
    };
    git-hooks = {
      url = "https://flakehub.com/f/cachix/git-hooks.nix/0.1";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs = {
    nixpkgs,
    formula,
    git-hooks,
    ...
  }: let
    system = "x86_64-linux";
    pkgs = nixpkgs.legacyPackages.${system};
    formulaPkg = formula.packages.${system}.default;

    # numéro de release (fichier BUILD écrit par la CI), 0 en local ; active la mise à jour automatique
    build =
      if builtins.pathExists ./BUILD
      then nixpkgs.lib.strings.trim (builtins.readFile ./BUILD)
      else "0";
    updaterEnabled =
      if build != "0"
      then "true"
      else "false";

    gameSrc = pkgs.lib.fileset.toSource {
      root = ./.;
      fileset = pkgs.lib.fileset.unions [
        ./build.fm
        ./src
        ./tests
        ./tools/gen_assets.fm
        ./icon.svg
        ./assets
      ];
    };

    desktopItems = [
      (pkgs.makeDesktopItem {
        name = "vitesse";
        desktopName = "Vitesse";
        genericName = "Jeu de course";
        comment = "Descente à grande vitesse : précision, sauts et boost";
        exec = "vitesse";
        icon = "vitesse";
        categories = ["Game" "ActionGame"];
        terminal = false;
      })
    ];

    preCommitCheck = git-hooks.lib.${system}.run {
      package = pkgs.prek;
      src = ./.;
      hooks = {
        alejandra.enable = true;
        deadnix.enable = true;
        statix.enable = true;
        end-of-file-fixer.enable = true;
        trim-trailing-whitespace.enable = true;
      };
    };

    # version de développement : raylib dynamique de nixpkgs, pas de mise à jour intégrée
    devPkg = pkgs.stdenvNoCC.mkDerivation {
      pname = "vitesse";
      version = "0.2.0";
      src = gameSrc;
      nativeBuildInputs = [formulaPkg pkgs.copyDesktopItems];
      buildInputs = [pkgs.raylib];
      inherit desktopItems;
      buildPhase = ''
        runHook preBuild
        mkdir -p build
        formula --release --out build build build.fm \
          -D ELF_INTERPRETER=${pkgs.glibc}/lib/ld-linux-x86-64.so.2 \
          -D RAYLIB_LIB=${pkgs.raylib}/lib
        runHook postBuild
      '';
      installPhase = ''
        runHook preInstall
        install -Dm755 build/vitesse $out/bin/vitesse
        install -Dm644 icon.svg $out/share/icons/hicolor/scalable/apps/vitesse.svg
        runHook postInstall
      '';
      dontPatchELF = true;
      meta.mainProgram = "vitesse";
    };

    # Linux portable : ELF64 dynamique direct sans chemin /nix/store, lie libraylib.so ($ORIGIN)
    portablePkg = pkgs.stdenvNoCC.mkDerivation {
      pname = "vitesse-linux-portable";
      version = "0.2.0";
      src = gameSrc;
      nativeBuildInputs = [formulaPkg];
      buildPhase = ''
        runHook preBuild
        mkdir -p build
        formula --release --out build build build.fm \
          -D ELF_INTERPRETER=/lib64/ld-linux-x86-64.so.2 \
          -D VITESSE_UPDATER=${updaterEnabled} \
          -D VITESSE_BUILD=${build} \
          -D OUTPUT_NAME=vitesse-linux-x86_64
        runHook postBuild
      '';
      installPhase = ''
        runHook preInstall
        install -Dm755 build/vitesse-linux-x86_64 $out/bin/vitesse-linux-x86_64
        runHook postInstall
      '';
      dontPatchELF = true;
      dontPatchShebangs = true;
    };

    # Windows : PE32+ natif émis directement par Formula (sans toolchain MinGW)
    windowsPkg = pkgs.stdenvNoCC.mkDerivation {
      pname = "vitesse-windows";
      version = "0.2.0";
      src = gameSrc;
      nativeBuildInputs = [formulaPkg];
      buildPhase = ''
        runHook preBuild
        mkdir -p build
        formula --target windows --release --out build build build.fm \
          -D VITESSE_UPDATER=${updaterEnabled} \
          -D VITESSE_BUILD=${build}
        runHook postBuild
      '';
      installPhase = ''
        runHook preInstall
        install -Dm755 build/vitesse.exe $out/bin/vitesse.exe
        runHook postInstall
      '';
      dontPatchELF = true;
      dontPatchShebangs = true;
    };

    # raylib.dll (Windows x86_64) compilée depuis les mêmes sources que pkgs.raylib,
    # sans dépendance DLL MinGW externe (uniquement des DLL système Windows)
    raylibWinDll = let
      mingwCC = pkgs.pkgsCross.mingw-msvcrt-x86_64.stdenv.cc;
    in
      pkgs.stdenvNoCC.mkDerivation {
        pname = "raylib-win64-dll";
        inherit (pkgs.raylib) version src;
        nativeBuildInputs = [mingwCC];
        buildPhase = ''
          runHook preBuild
          cd src
          mkdir -p obj
          CFLAGS="-O2 -s -DPLATFORM_DESKTOP_GLFW -DBUILD_LIBTYPE_SHARED -DGRAPHICS_API_OPENGL_33 -I. -Iexternal/glfw/include"
          pids=""
          for f in rcore rshapes rtextures rtext rmodels raudio rglfw; do
            x86_64-w64-mingw32-gcc $CFLAGS -c "$f.c" -o "obj/$f.o" &
            pids="$pids $!"
          done
          for p in $pids; do
            wait "$p"
          done
          x86_64-w64-mingw32-gcc -shared -s -o raylib.dll obj/*.o \
            -static-libgcc -Wl,--exclude-all-symbols \
            -lopengl32 -lgdi32 -lwinmm -lshell32 -lole32
          runHook postBuild
        '';
        installPhase = ''
          runHook preInstall
          install -Dm644 raylib.dll $out/bin/raylib.dll
          runHook postInstall
        '';
      };

    # archive Windows autonome : vitesse.exe + raylib.dll (aucune autre DLL requise)
    windowsZip = let
      mingwBinutils = pkgs.pkgsCross.mingw-msvcrt-x86_64.stdenv.cc.bintools.bintools_bin;
    in
      pkgs.runCommand "vitesse-windows-zip" {
        nativeBuildInputs = [pkgs.zip mingwBinutils];
      } ''
        mkdir -p vitesse "$out"
        cp ${windowsPkg}/bin/vitesse.exe vitesse/vitesse.exe
        cp ${raylibWinDll}/bin/raylib.dll vitesse/raylib.dll
        chmod 755 vitesse/vitesse.exe
        chmod 644 vitesse/raylib.dll
        # vérifie que chaque symbole importé de raylib.dll existe bien dans raylib.dll
        x86_64-w64-mingw32-objdump -p vitesse/vitesse.exe \
          | awk '/DLL Name: raylib\.dll/{f=1;next} /DLL Name:/||/^$/{if(f&&n>0)f=0} f && /<none>/{print $NF; n++}' \
          | sort -u > exe_imports.txt
        x86_64-w64-mingw32-objdump -p vitesse/raylib.dll \
          | awk '/\[Ordinal\/Name Pointer\]/{f=1;next} f && /^[[:space:]]+\[/{print $NF}' \
          | sort -u > dll_exports.txt
        missing=$(comm -23 exe_imports.txt dll_exports.txt)
        if [ -n "$missing" ]; then
          echo "ERREUR : symboles raylib.dll manquants dans vitesse.exe :"
          echo "$missing"
          exit 1
        fi
        # vérifie qu'aucun stub d'import non résolu (e9 00 00 00 00 cc) n'existe dans .text
        if x86_64-w64-mingw32-objdump -d vitesse/vitesse.exe | grep -q "e9 00 00 00 00"; then
          echo "ERREUR : stub d'import non résolu (jmp +0; int3) détecté dans vitesse.exe"
          exit 1
        fi
        zip -r "$out/vitesse-windows-x86_64.zip" vitesse
      '';

    # paquet installé (nix profile) : un lanceur exécute une copie modifiable de l'exécutable portable
    # (~/.local/share/vitesse/bin), pour que la mise à jour intégrée au jeu marche aussi sur NixOS
    defaultPkg = let
      libs = pkgs.lib.makeLibraryPath (with pkgs; [
        raylib
        libglvnd
        libx11
        libxrandr
        libxinerama
        libxcursor
        libxi
        libxext
        libxrender
        libxfixes
        alsa-lib
        libpulseaudio
      ]);
      script = pkgs.writeText "vitesse-lanceur" ''
        #!${pkgs.runtimeShell}
        set -eu
        LD=${pkgs.glibc}/lib/ld-linux-x86-64.so.2
        LIBS=/run/opengl-driver/lib:${libs}
        dir="''${XDG_DATA_HOME:-$HOME/.local/share}/vitesse/bin"
        copie="$dir/vitesse-linux-x86_64"
        store=@out@/libexec/vitesse-linux-x86_64
        mkdir -p "$dir"
        # la version installée par Nix remplace la copie seulement si elle est plus récente
        sb=$("$LD" --library-path "$LIBS" "$store" --build)
        lb=-1
        if [ -x "$copie" ]; then lb=$("$LD" --library-path "$LIBS" "$copie" --build 2>/dev/null || echo -1); fi
        if [ "$sb" -gt "$lb" ]; then cp -f "$store" "$copie.tmp"; chmod 755 "$copie.tmp"; mv -f "$copie.tmp" "$copie"; fi
        export VITESSE_EXE="$copie" VITESSE_LAUNCHER=@out@/bin/vitesse PATH="${pkgs.curl}/bin:$PATH"
        exec "$LD" --library-path "$LIBS" "$copie" "$@"
      '';
    in
      pkgs.stdenvNoCC.mkDerivation {
        pname = "vitesse";
        version = "0.2.0";
        dontUnpack = true;
        nativeBuildInputs = [pkgs.copyDesktopItems];
        inherit desktopItems;
        installPhase = ''
          runHook preInstall
          install -Dm755 ${portablePkg}/bin/vitesse-linux-x86_64 $out/libexec/vitesse-linux-x86_64
          install -Dm644 ${./icon.svg} $out/share/icons/hicolor/scalable/apps/vitesse.svg
          mkdir -p $out/bin
          substitute ${script} $out/bin/vitesse --subst-var out
          chmod 755 $out/bin/vitesse
          runHook postInstall
        '';
        meta.mainProgram = "vitesse";
      };

    formulaCheck =
      pkgs.runCommand "vitesse-formula-check" {
        nativeBuildInputs = [formulaPkg];
      } ''
        cp -r ${gameSrc} src
        chmod -R u+w src
        cd src
        formula check src/raylib
        formula check src/game
        formula check tests
        formula check tools/gen_assets.fm
        touch $out
      '';

    levelTestCheck =
      pkgs.runCommand "vitesse-level-test" {
        nativeBuildInputs = [formulaPkg];
      } ''
        cp -r ${gameSrc} src
        chmod -R u+w src
        cd src
        mkdir -p build "$TMPDIR/tmp-home" "$TMPDIR/tmp-data"
        formula --out build build build.fm \
          -D TARGET=test \
          -D ELF_INTERPRETER=${pkgs.glibc}/lib/ld-linux-x86-64.so.2 \
          -D RAYLIB_LIB=${pkgs.raylib}/lib
        HOME="$TMPDIR/tmp-home" XDG_DATA_HOME="$TMPDIR/tmp-data" ./build/level_test
        formula --release --out build build build.fm \
          -D TARGET=test \
          -D ELF_INTERPRETER=${pkgs.glibc}/lib/ld-linux-x86-64.so.2 \
          -D RAYLIB_LIB=${pkgs.raylib}/lib
        HOME="$TMPDIR/tmp-home" XDG_DATA_HOME="$TMPDIR/tmp-data" ./build/level_test
        touch $out
      '';
  in {
    packages.${system} = {
      default = defaultPkg;
      dev = devPkg;
      portable = portablePkg;
      windows = windowsPkg;
      raylib-win64 = raylibWinDll;
      windows-zip = windowsZip;
    };

    apps.${system}.default = {
      type = "app";
      program = "${defaultPkg}/bin/vitesse";
    };

    checks.${system} = {
      pre-commit = preCommitCheck;
      formula-check = formulaCheck;
      level-test = levelTestCheck;
    };

    formatter.${system} = pkgs.alejandra;

    devShells.${system}.default = pkgs.mkShell {
      packages = [
        formulaPkg
        pkgs.raylib
        pkgs.pkg-config
        pkgs.gnumake
        pkgs.xvfb-run
        pkgs.mesa
        pkgs.alejandra
        pkgs.deadnix
        pkgs.statix
      ];
      VITESSE_ELF_INTERPRETER = "${pkgs.glibc}/lib/ld-linux-x86-64.so.2";
      VITESSE_RAYLIB_LIB = "${pkgs.raylib}/lib";
      shellHook = ''
        export NIX_LD="${pkgs.glibc}/lib/ld-linux-x86-64.so.2"
        export NIX_LD_LIBRARY_PATH="${pkgs.raylib}/lib''${NIX_LD_LIBRARY_PATH:+:$NIX_LD_LIBRARY_PATH}"
        export LD_LIBRARY_PATH="${pkgs.raylib}/lib''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
        ${preCommitCheck.shellHook}
      '';
    };
  };
}
