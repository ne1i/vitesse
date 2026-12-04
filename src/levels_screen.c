// ---------------------------------------------------------------- Écran "Mes niveaux" : liste, jouer, éditer, importer, exporter
static void LevelsOpen(void) { state = ST_LEVELS; }
static void LevelsUpdate(float dt) { (void)dt; if (IsKeyPressed(KEY_ESCAPE)) state = ST_MENU; }
static void LevelsDraw(void) { DrawTextF("MES NIVEAUX", 20, 20, 30, WHITE); }
