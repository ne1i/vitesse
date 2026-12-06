# Architecture Formula de Vitesse

Ce document décrit la conception de Vitesse en Formula, ses modules, son lien avec Raylib 6.2 et sa stratégie mémoire.

## Découpage en modules

Vitesse remplace le build « unity » C (`main.c` qui inclut `src/*.c`) par deux modules Formula avec des frontières explicites :

- `src/raylib/` (`#module raylib`) : liaison FFI C exacte pour Raylib 6.2 et les appels `rlgl` utilisés par le rendu, plus les opérations vectorielles et matricielles 3D (`math3d.fm`). Ce module isole les noms d'ABI C (« when in Rome ») du reste du code.
- `src/game/` (`#module game`) : logique du jeu, physique, pistes, niveaux `.vniv`, replays `.vrep`, personnage, rendu 3D, HUD, éditeur de niveau, navigateur de niveaux, mise à jour automatique et point d'entrée `main`.

Les fichiers de `src/game/` partagent le même espace de noms `#module game` mais séparent les responsabilités :

- `types.fm` : constantes, énumérations typées (`Theme_Kind`, `Decor_Kind`, `Screen_State`, etc.), ensembles de bits (`Replay_Flags`) et structures d'état regroupées.
- `math_helpers.fm` : générateur pseudo-aléatoire déterministe (`Rng`), raccourcis vectoriels (`v3_*`), flux binaires petit-boutiste polymorphes (`Byte_Reader` / `Byte_Writer`), utilitaires UTF-8 et `cstring` sur arène de trame.
- `track.fm`, `tracks.fm` : piste échantillonnée, table des 6 thèmes `[Theme_Kind]Theme` (`Snow`, `Canyon`, `Sky`, `Neon`, `Volcan`, `Glacier`), table unique `OFFICIAL_TRACKS` des 9 pistes officielles et maillage GPU.
- `models.fm` : maillages 3D procéduraux à facettes sculptés par extrusion multi-anneaux (`mb_loft`) avec palettes perceptuelles OKLCH (`std:media/color`) et ombrage plat cuit par face, compilés une fois sur GPU et rendus avec `fog_shader` : personnage anatomique stop-motion (bassin/hanches sculptés, cuisses fuselées avec genouillères, tibias évasés sur bottes articulées, veste à capuche/sac à dos, casque/lunettes, planche double spatule à semelle darkslide), chalets alpins, pylônes et télécabines animées, anneaux aériens de boost, rails 3D, sapins enneigés, rochers taillés, cactus fleuris, bonhommes de neige, éoliennes, lanternes, pics de lave, flèches de glace et tours égaliseurs.
- `mountain.fm` : mode monde ouvert « Mont Vitesse » (giga montagne 2400 × 2400 m sur champ de hauteur continu avec 3 grandes lignes interconnectées — Crête des Sapins, Parc des Figures, Couloir Extrême — plus hors-piste libre à 360°). Utilise `std:math` (`Turns`, `smooth_step`), `std:geometry` (`Vec3`, `Quat`, `Aabb3`), `std:media/color` (palette d'altitude OKLCH précalculée par `#run`), `std:random` (`Xoshiro256++`) et la machine d'états `Ride_Stance :: union #no_nil { Carving, Airborne, Grinding, Darksliding }`.
- `level.fm` : modèle, validation, quantification, sérialisation, lecture tolérante et empreinte FNV-1a des niveaux `.vniv`.
- `effects.fm`, `player.fm`, `save.fm`, `audio.fm` : particules `#soa[MAX_PARTICLES]Particle` et popups, physique et figures à pas fixe (avec **Darkslide** `E`, rails 3D et anneaux aériens), fantômes `.sav` et synthèse audio du vent sans verrou (`Atomic(u32)`).
- `rider.fm`, `world.fm`, `hud.fm` : squelette IK 2-os du personnage sculpté avec bascule de planche `HALF_TURN` en darkslide, écharpe articulée à 5 segments, macro hygiénique `#expand` `scoped_matrix`, horloge stop-motion à 12 i/s (`F2`), rendu 3D, ciel, minicarte monde ouvert et HUD.
- `replay.fm`, `tricks_screen.fm`, `levels_screen.fm`, `editor.fm`, `updater.fm`, `app.fm` : replays `.vrep` v1-v4, démos 3D des figures, gestionnaire de niveaux, éditeur 3D en deux passes, mise à jour en arrière-plan (`std:threads`), capture vidéo MP4 (`VITESSE_DEMO_VIDEO`) et boucle principale.

## Vitrine Formula et fonctionnalités du langage

Le projet exploite directement les forces de Formula et de sa bibliothèque standard :

- **Angles en tours (`std:math.Turns`)** : orientation libre sur la montagne, inversion de planche en darkslide (`math.HALF_TURN`), rotations de figures et d'accessoires stop-motion.
- **Géométrie 3D (`std:geometry`)** : vecteurs `Vec3`, quaternions `quat_from_axis_turns`, boîtes englobantes `Aabb3` pour les rails et anneaux.
- **Couleur perceptuelle (`std:media/color`)** : palettes OKLCH/OKLab précalculées à la compilation via `#run` (`MOUNTAIN_PALETTE :: #run ...`).
- **Aléatoire explicite (`std:random`)** : générateur `Xoshiro256++` sans état global pour le placement déterministe des forêts, chalets, rails et tremplins.
- **Machine d'états typée (`union #no_nil`)** : `Ride_Stance` regroupe `Carving`, `Airborne`, `Grinding` et `Darksliding` avec filtrage exhaustif par motif (`switch s in stance`).
- **Mémoire orientée données (`#soa`) et macros (`#expand`)** : particules en Structure-of-Arrays `#soa[MAX_PARTICLES]Particle` et macro hygiénique `scoped_matrix` garantissant l'appariement `rlPushMatrix` / `rlPopMatrix`.

## Animation style stop-motion

L'animation visuelle utilise une horloge quantifiée à 12 images par seconde (`STOP_MOTION_FPS`) indépendante de la simulation physique (240 Hz) et de la caméra :

- Le personnage quantifie sa pose IK (`crouch`, `squash`, `air_k`, `tuck_k`, `boost_k`, `grab_blend`, `steer`, `spin`, `flip`, temps de flottement), amplifie le tassement/étirement sur les sauts et réceptions, et applique un micro-tremblement déterministe par image stop-motion.
## Pipeline d'assets `.rodata`, rendu cel-shading et Mont Vitesse SSX

- **Registre d'assets `.rodata` en formats standards** (`src/game/assets.fm`) : tous les assets résident en formats standards dans `assets/` — maillages Wavefront `.obj` sculptés sous Blender (`tools/world_blender.py` -> `assets/models/*.obj` : arche rocheuse, portique festival, anneau turbine, chalet, télécabine, sapin), police TrueType (`assets/street_font.ttf`, `Rubik-BlackItalic`), atlas pixel-art (`assets/rider_atlas.png`, `rider_model.h` via `tools/rider_blender.py`) et icône (`assets/icon.png`). Chaque fichier est embarqué directement dans `.rodata` à la compilation via `#load` et chargé par un parseur `.obj` natif avec normales lissées (`vn`) et couleurs perceptuelles OKLCH.
- **Shaders procéduraux lissés façon Lethal League Blaze / Jet Set Radio** (`FOG_FS` dans `app.fm`, `rider_shader` dans `rider.fm`, `PARTICLE_FS` dans `effects.fm`) : normales analytiques lissées par sommet (`mesh_builder_quad_smooth`), bruit FBM apériodique à déformation de domaine (aucune répétition), cel-shading doux avec trame halftone atténuée par la distance, tone-mapping doux des hautes lumières et gradients perceptuels OKLab par sommet. Les particules `#soa` utilisent un shader dédié (`draw_particles_3d`) produisant des traînées d'étincelles lumineuses alignées sur la vitesse et des nuages de neige cerclés à l'encre.
- **Interface street/grunge** (`hud.fm`, `mountain.fm`) : police `Rubik-BlackItalic` chargée depuis `.rodata`, panneaux parallélogrammes inclinés (`draw_skew_panel`) avec ombres franches à l'encre, jauges segmentées en diagonale et bannières de combo inclinées.
- **Animation stop-motion 10 i/s et Mont Vitesse SSX** (`rider.fm`, `mountain.fm`) : poses du squelette (carving, Powerslide/Backslide à 68° sur `Ctrl`, Darkslide inversé d'un demi-tour sur `E`, grabs, écharpe 6 segments) cadencées à 10 i/s sur caméra fluide 60 i/s (`F2`). Vallée alpine de 920×2160 m avec superpipe canyon, falaises étagées, sky-rails à capture directe, chaînes de 3 anneaux sur parabole balistique exacte, inclinaison de planche alignée au tangage et au dévers, palette `#run` OKLCH, `Ride_Stance` (`union #no_nil`) et `std:random` `Xoshiro256++`.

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
