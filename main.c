// VITESSE : build « unity ». Chaque module de src/ est inclus ici, dans l'ordre : le compilateur voit
// un seul fichier, donc le jeu se compile exactement comme avant le découpage. Un module peut utiliser
// tout ce qui est défini dans les modules inclus avant lui.
#include "src/base.c"                  // en-tête : includes, constantes, texte, RNG
#include "src/track.c"                 // piste : échantillons, thèmes visuels, construction (builder)
#include "src/tracks.c"                // tracés des 7 pistes
#include "src/level.c"                 // niveaux des joueurs : modèle, format texte, construction
#include "src/effects.c"               // effets (neige, lignes de vitesse, popups)
#include "src/player.c"                // joueur : physique, atterrissage, tricks
#include "src/save.c"                  // fantôme et records
#include "src/audio.c"                 // audio (vent)
#include "src/rider.c"                 // personnage : maillages, shader, squelette, animation
#include "src/world.c"                 // rendu du monde (piste, portes, décor)
#include "src/game.c"                  // état du jeu, boucle de course, HUD, menu
#include "src/replay.c"                // replays : format, enregistrement, liste, lecteur
#include "src/updater.c"               // mise à jour automatique
#include "src/tricks_screen.c"         // écran des tricks (démos 3D)
#include "src/editor.c"                // éditeur de niveau
#include "src/levels_screen.c"         // écran Mes niveaux
#include "src/app.c"                   // survol du menu et main()
