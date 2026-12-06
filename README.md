# Vitesse

Jeu de descente à grande vitesse : précision, sauts, figures et éditeur de pistes.

Les exécutables prêts à l'emploi sont disponibles dans les [Releases](../../releases).

## Build avec Nix

Le jeu est écrit en [Formula](https://github.com/sachahjkl/formula) et s'appuie sur Raylib.

```sh
nix run                  # lancer le jeu
nix develop              # environnement avec formula, raylib et les outils de vérification
nix flake check          # lancer les vérifications et les tests headless
nix build .#portable     # exécutable Linux portable
nix build .#windows      # exécutable Windows (.exe)
```
