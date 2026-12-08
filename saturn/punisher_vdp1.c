#include "punisher_vdp1.h"
#include <string.h>

static int floor_div(int a, int b)
{
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}
static int screen_x(int x, PunisherScreen screen)
{
    return screen == PUNISHER_FIT_352 ? floor_div(x * 352, 384) : x - 16;
}

int punisher_vdp1_build(vdp1_cmdt_t *commands, unsigned capacity,
    const CpsDashTile *tiles, unsigned count, PunisherScreen screen,
    PunisherResolve resolve, void *context, PunisherDraw *result)
{
    unsigned used = 2, i;
    if (!result) return -1;
    memset(result, 0, sizeof(*result));
    if (!commands || !resolve || (!tiles && count) || capacity < 3 ||
        ((uintptr_t)commands & 31u) ||
        (screen != PUNISHER_FIT_352 && screen != PUNISHER_CROP_352)) return -1;
    memset(commands, 0, 3 * sizeof(*commands));
    vdp1_cmdt_system_clip_coord_set(&commands[0]);
    vdp1_cmdt_vtx_system_clip_coord_set(&commands[0], INT16_VEC2(351, 223));
    vdp1_cmdt_local_coord_set(&commands[1]);
    vdp1_cmdt_vtx_local_coord_set(&commands[1], INT16_VEC2(0, 0));
    vdp1_cmdt_end_set(&commands[2]);
    for (i = count; i > 0; i--) {
        const CpsDashTile *t = &tiles[i - 1];
        PunisherTexture texture;
        vdp1_cmdt_t *cmd;
        int status = resolve(context, t->code, t->palette, &texture);
        if (status == 0) { result->blanks++; continue; }
        if (status != 1) { result->missing++; goto fail; }
        if ((texture.texture & 7u) || (texture.clut & 31u)) {
            result->bad_alignment++; goto fail;
        }
        if (used + 1 >= capacity) goto fail;
        cmd = &commands[used++];
        memset(cmd, 0, sizeof(*cmd));
        /* Crop mode is native 16x16: use the dedicated sprite primitive.
         * Distorted quads are only needed by the horizontal fit mode. */
        if(screen==PUNISHER_CROP_352)vdp1_cmdt_normal_sprite_set(cmd);
        else vdp1_cmdt_distorted_sprite_set(cmd);
        /* 16-colour CLUT, end-code disabled, transparent pen zero enabled.
         * CPS pen 15 has already been mapped to Saturn pen 0 by the packer. */
        cmd->cmd_pmod = 0x0088;
        vdp1_cmdt_color_mode1_set(cmd, texture.clut);
        vdp1_cmdt_char_base_set(cmd, texture.texture);
        vdp1_cmdt_char_size_set(cmd, 16, 16);
        vdp1_cmdt_char_flip_set(cmd, (vdp1_cmdt_char_flip_t)
            ((t->flip_x ? VDP1_CMDT_CHAR_FLIP_H : 0) | (t->flip_y ? VDP1_CMDT_CHAR_FLIP_V : 0)));
        cmd->cmd_xa = cmd->cmd_xd = (int16_t)screen_x(t->x, screen);
        cmd->cmd_xb = cmd->cmd_xc = (int16_t)(screen_x(t->x + 16, screen) - 1);
        cmd->cmd_ya = cmd->cmd_yb = t->y;
        cmd->cmd_yc = cmd->cmd_yd = (int16_t)(t->y + 15);
        result->sprites++;
    }
    memset(&commands[used], 0, sizeof(*commands));
    vdp1_cmdt_end_set(&commands[used]);
    result->commands = used + 1;
    return 0;
fail:
    memset(&commands[2], 0, sizeof(*commands));
    vdp1_cmdt_end_set(&commands[2]);
    result->commands = 3;
    return -1;
}
