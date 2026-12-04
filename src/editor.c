// ---------------------------------------------------------------- Éditeur de niveau
// CONTRAT avec l'intégration (app.c, game.c) : signatures ci-dessous à garder.
// L'éditeur travaille sur curLevel (level.c). Il gère lui-même son entrée clavier/souris et son rendu complet
// (3D + interface) quand state == ST_EDITOR. Annuler/rétablir : Ctrl+Z / Ctrl+Y (et Ctrl+Maj+Z).
static bool editorTesting = false;   // vrai pendant un test lancé depuis l'éditeur (Échap ou l'arrivée y ramènent)

static void EditorOpen(void) { state = ST_EDITOR; }    // ouvre l'éditeur sur curLevel
static void EditorUpdate(float dt) { (void)dt; if (IsKeyPressed(KEY_ESCAPE)) state = ST_MENU; }
static void EditorDraw(void) { ClearBackground(BLACK); DrawTextF("EDITEUR", 20, 20, 30, WHITE); }   // appelé entre BeginDrawing et EndDrawing
static void EditorReturnFromTest(void) { editorTesting = false; state = ST_EDITOR; } // appelé par le jeu à la fin d'un test
