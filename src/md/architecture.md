# Architecture Formula de Vitesse

Ce document décrit la conception de Vitesse en Formula, ses modules, son lien avec Raylib 6.2 et sa stratégie mémoire.

## Découpage en modules

Vitesse remplace le build « unity » C (`main.c` qui inclut `src/*.c`) par deux modules Formula avec des frontières explicites :

- `src/raylib/` (`#module raylib`) : liaison FFI C exacte pour Raylib 6.2 et les appels `rlgl` utilisés par le rendu, plus les opérations vectorielles et matricielles 3D (`math3d.fm`). Ce module isole les noms d'ABI C (« when in Rome ») du reste du code.
- `src/game/` (`#module game`) : logique du jeu, physique, pistes, niveaux `.vniv`, replays `.vrep`, personnage, rendu 3D, HUD, éditeur de niveau, navigateur de niveaux, mise à jour automatique et point d'entrée `main`.

Les fichiers de `src/game/` partagent le même espace de noms `#module game` mais séparent les responsabilités :

- `types.fm` : constantes, énumérations typées, ensembles de bits (`Replay_Flags`), et structures d'état regroupées.
- `math_helpers.fm` : générateur pseudo-aléatoire déterministe (`Rng`), arrondi/formatage en centièmes pour `.vniv`, et utilitaires UTF-8 / `cstring` sur arène de trame.
- `track.fm`, `tracks.fm` : piste échantillonnée, table des thèmes `[Theme_Kind]Theme`, constructeur de piste et maillage GPU.
- `level.fm` : modèle, validation, quantification, sérialisation, lecture tolérante et empreinte FNV-1a des niveaux `.vniv`.
- `effects.fm`, `player.fm`, `save.fm`, `audio.fm` : particules/popups, physique et figures à pas fixe, fantômes `.sav` et synthèse audio du vent sans verrou (`Atomic(u32)`).
- `rider.fm`, `world.fm`, `hud.fm` : modèle du personnage (parsé nativement depuis `#load("../../rider_model.h")` au démarrage), texture `#load("../../assets/rider_atlas.png")`, rendu 3D, ciel et interface.
- `replay.fm`, `tricks_screen.fm`, `levels_screen.fm`, `editor.fm`, `updater.fm`, `app.fm` : replays `.vrep` v1-v4, démos 3D des figures, gestionnaire de niveaux, éditeur 3D en deux passes, mise à jour en arrière-plan (`std:threads`) et boucle principale.

## Construction et exécutables

`build.fm` pilote le compilateur Formula via `base:compiler` sans éditeur de liens externe :

- Sous Linux : `elf.write_dynamic` émet un ELF64 dynamique lié uniquement à `libraylib.so` (découverte automatique des symboles étrangers référencés). Toutes les opérations système, fichiers, mathématiques, threads et temps passent par `std:*` sans dépendance `libc`.
- Sous Windows (`--target windows`) : `pe.write_windows` émet un PE32+ autonome important `kernel32.dll` et `raylib.dll`.
- Les tests headless (`tests/level_test.fm`) compilent et s'exécutent sans ouvrir de fenêtre.

## Compatibilité des données et formats

- Les formats `.vniv` (niveaux texte), `.vrep` (replays binaires compressés via `CompressData`/`DecompressData` de Raylib) et `.sav` (records et fantômes) conservent exactement leurs octets, empreintes et sémantiques existants.
- `rider_model.h` et `assets/rider_atlas.png` restent inchangés et sont embarqués au moment de la compilation par `#load`.

## Gestion de la mémoire

- Les chaînes temporaires (`cstring`, formatage HUD et chemins) utilisent un tampon d'arène de trame réinitialisé à chaque image (`frame_arena`), sans fuite ni tampon statique `TextFormat`.
- Les gros états persistants (piste, historique de l'éditeur, enregistreur de replay, fantôme) sont alloués explicitement sur le tas `std:os.heap_allocator()` au démarrage pour éviter de gonfler la pile ou `.bss`.
- Les tampons transmis à `UploadMesh` / `UnloadModel` de Raylib sont alloués avec `raylib.MemAlloc` car Raylib les libère via `RL_FREE`.

## Alternatives refusées

- **Réutiliser le générateur Raylib 5.5 JSON** : refusé, car Nixpkgs fournit Raylib 6.2 dont la disposition de `Mesh`, `Model` (`ModelSkeleton`) et la signature de `DrawCircleGradient` diffèrent de 5.5. Une liaison vérifiée contre les en-têtes 6.2 élimine tout décalage ABI.
- **Convertir `rider_model.h` à la main en `.fm`** : refusé, car `AGENTS.md` interdit d'éditer ce fichier généré par Blender. Embarquer `rider_model.h` via `#load` et le parser nativement au lancement garantit une source unique de vérité.
