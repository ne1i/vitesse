# Consignes pour les agents

- **Toujours tester en headless.** Ne jamais ouvrir de fenêtre sur le bureau de l'utilisateur. Lancer le jeu sous Xvfb :
  `nix-shell -p xvfb-run xdotool imagemagick --run "env -u WAYLAND_DISPLAY xvfb-run -a -s '-screen 0 1280x720x24' ./vitesse"`
  (captures automatiques : `VITESSE_SHOT=<dossier> VITESSE_TRACK=<n>`).
- Pendant les tests, `HOME` et `XDG_DATA_HOME` pointent vers un dossier temporaire, pour ne pas toucher aux replays ni aux records de l'utilisateur.
- Arrêter les processus par PID, jamais `pkill -f` avec un motif présent dans sa propre ligne de commande.
- Ne jamais mettre à jour l'installation de l'utilisateur (`nix profile upgrade` ou autre) sauf demande explicite.
- Build : `nix-shell --run make`. Le binaire portable ne tourne pas directement sous NixOS : utiliser `./vitesse`.
- Code : build « unity » : `main.c` inclut les modules de `src/` dans l'ordre ; tout est `static`, un module voit ce qui est défini avant lui. Plusieurs agents en parallèle : chacun compile vers son propre binaire (pas `make`, qui écrit `./vitesse`).
- Tests : `make test` (format des niveaux, `tests/level_test.c`). Captures headless : `VITESSE_SHOT` (course auto, écrit dans le dossier courant), `VITESSE_RIDERSHOT=<dossier>` (personnage), `VITESSE_EDITORSHOT=<dossier>` (éditeur, Xvfb en 1920x1080), `VITESSE_LEVEL=<fichier.vniv>` (course sur un niveau joueur).
- Le modèle du rider est généré par `tools/rider_blender.py` (Blender sur la machine `ssh home`) : il produit `rider_model.h` et `assets/rider_atlas.png`. Ne pas éditer ces fichiers à la main.
- Répondre en français.
