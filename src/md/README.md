# Vitesse : l'intention

Ce dossier contient l'intention technique de Vitesse (<https://srcmd.org>). Lisez ce fichier en premier.

## Vue d'ensemble

Vitesse est un jeu de descente 3D axé sur la vitesse, les sauts, les figures et la création de pistes. Le jeu inclut six pistes officielles, une zone d'entraînement, un éditeur de niveau 3D, un système de replays portables (`.vrep`), des niveaux texte (`.vniv`) et des fantômes locaux (`.sav`).

## Subtilités importantes

- Les pistes officielles, les niveaux joueurs (`.vniv`), les replays (`.vrep`) et les sauvegardes (`.sav`) utilisent des formats déterministes identiques sous Linux et Windows.
- Tous les assets 3D (`assets/models/*.obj`, `assets/models/rider.skin`) et l'atlas du personnage (`assets/rider_atlas.png`) sont générés en Formula pur par `tools/gen_assets.fm` (`make assets`) et embarqués dans `.rodata` via `#load`. Ne pas modifier ces fichiers générés à la main.
- Tous les tests automatisés et captures de vérification tournent en mode headless sans ouvrir de fenêtre sur le bureau.

## File Index

- [architecture.md](architecture.md) : architecture Formula, découpage des modules, liaison Raylib 6.2, construction et stratégie mémoire.
