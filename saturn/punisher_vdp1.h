#ifndef PUNISHER_VDP1_H
#define PUNISHER_VDP1_H
#include <yaul.h>
#include "cpsdash_objects.h"

typedef struct { uint32_t texture, clut; } PunisherTexture;
/* 1 resident, 0 known blank, -1 missing: missing resources fail the picture. */
typedef int (*PunisherResolve)(void *, uint32_t code, unsigned palette, PunisherTexture *);
typedef enum { PUNISHER_FIT_352, PUNISHER_CROP_352 } PunisherScreen;
typedef struct { unsigned commands, sprites, blanks, missing, bad_alignment; } PunisherDraw;

/* Requires 32-byte aligned command storage, including three control entries.
 * Builds only; frame sync, texture lifetimes and background priorities stay
 * with the platform owner. Returns 0 success, -1 invalid/incomplete picture. */
int punisher_vdp1_build(vdp1_cmdt_t *commands, unsigned capacity,
    const CpsDashTile *tiles, unsigned count, PunisherScreen screen,
    PunisherResolve resolve, void *context, PunisherDraw *result);
#endif
