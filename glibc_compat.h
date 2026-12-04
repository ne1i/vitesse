// Compatibilité glibc pour le binaire Linux portable.
// Les glibc récentes ont publié de nouvelles versions de symbole pour certaines fonctions
// mathématiques (2.35, 2.38, 2.43). On force les versions historiques (GLIBC_2.2.5, x86_64),
// présentes dans toutes les glibc : le binaire tourne alors avec glibc >= 2.34.
#ifdef __linux__
#include <features.h>
#endif
#if defined(__linux__) && defined(__x86_64__) && defined(__GLIBC__)
__asm__(".symver sqrtf,sqrtf@GLIBC_2.2.5");
__asm__(".symver atan2f,atan2f@GLIBC_2.2.5");
__asm__(".symver asinf,asinf@GLIBC_2.2.5");
__asm__(".symver acosf,acosf@GLIBC_2.2.5");
__asm__(".symver fmodf,fmodf@GLIBC_2.2.5");
__asm__(".symver fmod,fmod@GLIBC_2.2.5");
__asm__(".symver hypot,hypot@GLIBC_2.2.5");
__asm__(".symver hypotf,hypotf@GLIBC_2.2.5");
#endif
