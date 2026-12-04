// VITESSE — jeu de descente axé vitesse / précision
// Contrôles : Q/D tourner, Z ollie (sol) / plonger (air), S position aéro (sol) / redresser (air),
//             Shift drift (charge le boost), Espace boost, R recommencer, Echap menu.
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../rider_model.h"   // personnage modélisé dans Blender (tools/rider_blender.py)

#define MAX_SAMPLES 6000
#define MAX_OBJS 1024
#define MAX_TREES 6000
#define GHOST_HZ 30
#define MAX_GHOST (GHOST_HZ * 600)
#define GRAV 20.0f
#define DEG (PI / 180.0f)
#define NUM_TRACKS 6
#define TRAINING NUM_TRACKS      // index menu du mode entraînement
#define NUM_MENU (NUM_TRACKS + 1)
#define NUM_CP 3

// ---------------------------------------------------------------- Texte (police par défaut de raylib)
static void DrawTextF(const char *t, int x, int y, int size, Color c) { DrawText(t, x, y, size, c); }
static int MeasureTextF(const char *t, int size) { return MeasureText(t, size); }

// ---------------------------------------------------------------- RNG
static unsigned int rngState = 1;
static float frand(void) { rngState = rngState * 1664525u + 1013904223u; return (rngState >> 8) / 16777216.0f; }
static float frange(float a, float b) { return a + (b - a) * frand(); }
