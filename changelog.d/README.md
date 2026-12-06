# changelog.d

Ce dossier contient un fragment par changement visible qui ne figure dans aucune version publiée. `CHANGELOG.md` contient les versions publiées.

## Format

Nommez chaque fragment `changelog.d/<aaaammjj-hhmmss>-<sujet>.md`. Le sujet contient uniquement les lettres minuscules `a` à `z`, les chiffres et `-`, sur au plus 48 octets.

```
type: Added

**Résumé court** : ce qui change pour l'utilisateur en une ou deux phrases.
```

- La ligne 1 est `type: <type>`. Le type est `Added`, `Changed`, `Deprecated`, `Removed`, `Fixed` ou `Security`.
- La ligne 2 est vide.
- Le texte forme un seul paragraphe, sans ligne vide, sans titre et sans liste.
- Commencez par un résumé court en gras, puis décrivez l'effet pour l'utilisateur.

## Publication

Lors d'une publication, l'outil du projet déplace les fragments dans une nouvelle section de `CHANGELOG.md`, puis les supprime.
