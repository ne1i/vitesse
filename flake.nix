{
  description = "VITESSE — descente à grande vitesse, précision et boost.";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAll = f: nixpkgs.lib.genAttrs systems (s: f nixpkgs.legacyPackages.${s});
      cflags = "-O2 -std=gnu17 -Wall -Wextra -Wno-missing-field-initializers";
      # numéro de release (fichier BUILD écrit par la CI), 0 en local ; active la mise à jour automatique
      build = if builtins.pathExists ./BUILD then nixpkgs.lib.strings.trim (builtins.readFile ./BUILD) else "0";
      updater = "-DVITESSE_UPDATER=1 -DVITESSE_BUILD=${build}";
      gameSrc = pkgs: pkgs.lib.fileset.toSource {
        root = ./.;
        fileset = pkgs.lib.fileset.unions [ ./main.c ./src ./icon.svg ./glibc_compat.h ./rider_model.h ./assets ];
      };

      # raylib en bibliothèque statique, GLFW embarqué (X11 + Wayland chargés à l'exécution via dlopen)
      raylibStatic = pkgs: extra: pkgs.stdenv.mkDerivation {
        pname = "raylib-static";
        version = pkgs.raylib.version;
        src = pkgs.raylib.src;
        nativeBuildInputs = [ pkgs.buildPackages.cmake ];
        cmakeFlags = [
          "-DPLATFORM=Desktop"
          "-DBUILD_SHARED_LIBS=OFF"
          "-DUSE_EXTERNAL_GLFW=OFF"
          "-DBUILD_EXAMPLES=OFF"
        ] ++ extra.flags;
        buildInputs = extra.inputs;
        NIX_CFLAGS_COMPILE = extra.cflags or "";
      };
    in {
      packages = forAll (pkgs:
        let
          rlLinux = raylibStatic pkgs {
            # le collage d'image du presse-papiers appelle Xlib directement : inutile ici, désactivé
            flags = [ "-DGLFW_BUILD_X11=ON" "-DGLFW_BUILD_WAYLAND=OFF" "-DCUSTOMIZE_BUILD=ON" "-DSUPPORT_CLIPBOARD_IMAGE=OFF"
                    ];
            cflags = "-include ${./glibc_compat.h}";
            inputs = with pkgs; [ libx11 libxrandr libxinerama libxcursor libxi libxext libxrender libxfixes xorgproto libGL ];
          };
          win = pkgs.pkgsCross."mingw-msvcrt-x86_64";
          rlWin = raylibStatic win { flags = [ ]; inputs = [ ]; };
        in rec {
          # version de développement : raylib dynamique de nixpkgs, pas de mise à jour intégrée
          dev = pkgs.stdenv.mkDerivation {
            pname = "vitesse";
            version = "0.1";
            src = gameSrc pkgs;
            nativeBuildInputs = [ pkgs.pkg-config pkgs.copyDesktopItems ];
            buildInputs = [ pkgs.raylib ];
            desktopItems = [
              (pkgs.makeDesktopItem {
                name = "vitesse";
                desktopName = "Vitesse";
                genericName = "Jeu de course";
                comment = "Descente à grande vitesse : précision, sauts et boost";
                exec = "vitesse";
                icon = "vitesse";
                categories = [ "Game" "ActionGame" ];
                terminal = false;
              })
            ];
            buildPhase = ''
              $CC ${cflags} -o vitesse main.c $(pkg-config --cflags --libs raylib) -lm
            '';
            installPhase = ''
              runHook preInstall
              install -Dm755 vitesse $out/bin/vitesse
              install -Dm644 icon.svg $out/share/icons/hicolor/scalable/apps/vitesse.svg
              runHook postInstall
            '';
            meta.mainProgram = "vitesse";
          };

          # Linux portable : raylib + GLFW intégrés, ne dépend que de la libc (GL/X11/son chargés à l'exécution)
          portable = pkgs.stdenv.mkDerivation {
            pname = "vitesse-linux-portable";
            version = "0.1";
            src = gameSrc pkgs;
            nativeBuildInputs = [ pkgs.patchelf ];
            NIX_DONT_SET_RPATH = true; # aucun chemin /nix/store dans le binaire
            buildPhase = ''
              $CC ${cflags} ${updater} -include glibc_compat.h -o vitesse main.c -I${rlLinux}/include ${rlLinux}/lib/libraylib.a \
                -lm -ldl -lpthread -static-libgcc
            '';
            installPhase = ''
              install -Dm755 vitesse $out/bin/vitesse-linux-x86_64
              # chargeur standard des distributions, pas de chemins /nix/store
              patchelf --set-interpreter /lib64/ld-linux-x86-64.so.2 --remove-rpath $out/bin/vitesse-linux-x86_64
            '';
            dontPatchELF = true;
            dontPatchShebangs = true;
          };

          # Windows : .exe autonome (raylib, libgcc et threads liés en statique)
          windows = win.stdenv.mkDerivation {
            pname = "vitesse-windows";
            version = "0.1";
            src = gameSrc pkgs;
            buildPhase = ''
              # icône du .exe (et de la fenêtre : ressource GLFW_ICON)
              (cd assets && ${win.stdenv.cc.targetPrefix}windres vitesse.rc -O coff -o ../icon.o)
              $CC ${cflags} ${updater} -o vitesse.exe main.c icon.o -I${rlWin}/include ${rlWin}/lib/libraylib.a \
                -lopengl32 -lgdi32 -lwinmm -luser32 -lshell32 -lurlmon -static -mwindows
            '';
            installPhase = ''
              install -Dm755 vitesse.exe $out/bin/vitesse.exe
            '';
          };

          # paquet installé (nix profile) : un lanceur exécute une copie modifiable de l'exécutable portable
          # (~/.local/share/vitesse/bin), pour que la mise à jour intégrée au jeu marche aussi sur NixOS
          default = if pkgs.stdenv.hostPlatform.system != "x86_64-linux" then dev else
            let
              libs = pkgs.lib.makeLibraryPath (with pkgs; [ libglvnd libx11 libxrandr libxinerama libxcursor libxi libxext libxrender libxfixes alsa-lib libpulseaudio ]);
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
            in pkgs.stdenv.mkDerivation {
              pname = "vitesse";
              version = "0.1";
              dontUnpack = true;
              nativeBuildInputs = [ pkgs.copyDesktopItems ];
              desktopItems = dev.desktopItems;
              installPhase = ''
                runHook preInstall
                install -Dm755 ${portable}/bin/vitesse-linux-x86_64 $out/libexec/vitesse-linux-x86_64
                install -Dm644 ${./icon.svg} $out/share/icons/hicolor/scalable/apps/vitesse.svg
                mkdir -p $out/bin
                substitute ${script} $out/bin/vitesse --subst-var out
                chmod 755 $out/bin/vitesse
                runHook postInstall
              '';
              meta.mainProgram = "vitesse";
            };
        });

      apps = forAll (pkgs: {
        default = { type = "app"; program = "${self.packages.${pkgs.system}.default}/bin/vitesse"; };
      });

      devShells = forAll (pkgs: {
        default = pkgs.mkShell {
          packages = [ pkgs.raylib pkgs.pkg-config pkgs.gcc pkgs.gnumake ];
        };
      });
    };
}
