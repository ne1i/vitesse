# Consignes pour les agents

- **Toujours tester en headless.** Ne jamais ouvrir de fenêtre sur le bureau de l'utilisateur. Lancer le jeu sous Xvfb avec rendu logiciel Mesa :
  `nix develop --command sh -c "LIBGL_ALWAYS_SOFTWARE=1 env -u WAYLAND_DISPLAY xvfb-run -a -s '-screen 0 1280x720x24' ./vitesse"`
  (captures automatiques : `VITESSE_SHOT=1 VITESSE_TRACK=<n>`).
- Pendant les tests, `HOME` et `XDG_DATA_HOME` pointent vers un dossier temporaire, pour ne pas toucher aux replays ni aux records de l'utilisateur.
- Arrêter les processus par PID, jamais `pkill -f` avec un motif présent dans sa propre ligne de commande.
- Ne jamais mettre à jour l'installation de l'utilisateur (`nix profile upgrade` ou autre) sauf demande explicite.
- Build : `nix develop --command make` (rapide, sans optimisation) ou `make release` (`--release`). Le script de compilation est `build.fm`. Le binaire portable ne tourne pas directement sous NixOS : utiliser `./vitesse` ou `nix run`.
- Code : modules Formula dans `src/raylib/` (bindings Raylib 6.2 + rlgl) et `src/game/` (simulation, rendu, éditeur, replays, sauvegarde, audio, mise à jour). Plusieurs agents en parallèle : passer `OUTPUT_NAME` et `--out <dossier>` différents à `formula build build.fm` (pas `make`, qui écrit `./vitesse`).
- Tests : `make check` (`formula check` sur `src/raylib`, `src/game` et `tests`) et `make test` (format des niveaux, `tests/level_test.fm`). Captures headless : `VITESSE_SHOT=1` (course auto, écrit dans le dossier courant), `VITESSE_RIDERSHOT=<dossier>` (personnage), `VITESSE_EDITORSHOT=<dossier>` (éditeur, Xvfb en 1920x1080), `VITESSE_LEVEL=<fichier.vniv>` (course sur un niveau joueur).
- Les assets 3D (`assets/models/*.obj`, `assets/models/rider.skin`) et l'atlas du personnage (`assets/rider_atlas.png`) sont générés en Formula pur par `tools/gen_assets.fm` (`make assets`). Ne pas éditer ces fichiers générés à la main ; `src/game/assets.fm` les intègre dans `.rodata` via `#load`.
- Répondre en français.

## Changelog

- `CHANGELOG.md` suit [Keep a Changelog 1.1.0](https://keepachangelog.com/fr/1.1.0/) et le versionnement sémantique.
- Ne modifiez pas `CHANGELOG.md` à la main. Écrivez chaque changement visible par l'utilisateur dans un fragment de `changelog.d/`, dans le même commit. Voir [changelog.d/README.md](changelog.d/README.md).
- Un changement invisible pour l'utilisateur n'a pas de fragment.

## Roadmap

- `ROADMAP.md` liste le travail prévu du projet dans l'ordre `## Now`, `## Next`, `## Later` et, en option, `## Maybe`, sans dates.
- Chaque entrée commence par un résumé court en gras, suivi d'une ou deux phrases sur l'effet pour l'utilisateur.
- Supprimez une entrée dans le même commit que son fragment de changelog quand le travail est terminé.

## Intent

Ce projet suit <https://srcmd.org> dans le dossier `src/md`. Lisez [src/md/README.md](src/md/README.md) en premier.

- Modifiez l'intention avant le code et les tests. Un changement de conception met à jour son fichier d'intention dans le même commit.
- L'index `## File Index` de `src/md/README.md` liste chaque autre fichier du dossier.
- Les plans en cours vont dans `tmp/`, ignoré par git.
