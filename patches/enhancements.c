#include "patches.h"
#include "sm64.h"

#include "engine/graph_node.h"
#include "engine/math_util.h"
#include "game/camera.h"
#include "game/game_init.h"
#include "game/level_update.h"
#include "game/main.h"
#include "game/memory.h"
#include "game/profiler.h"

// The enhancements other than widescreen (widescreen.c), each read from its Graphics option (src/game/config.cpp)
// and each drawing as the game does at its Original value.

// The game's own functions and data this file uses that its headers leave out, by their names in syms/.
extern s16 gMatStackIndex;
extern Mtx *gMatStackFixed[32];
extern u16 sRenderedFramebuffer;
void geo_process_node_and_siblings(struct GraphNode *firstNode);

// Input Lag (game_init.c, the game's). The game triple-buffers: each frame it hands the graphics task of the frame it
// just worked out to the RCP, and at the next retrace shows the framebuffer of the frame before (sRenderedFramebuffer),
// which keeps one frame drawn ahead of the screen for an RCP that can take longer than a frame. The runtime's RCP
// draws a frame in the order it was handed over, before any later swap is shown, so Reduced shows the frame just
// handed over instead (sRenderingFramebuffer): one game frame, 33 ms, sooner. The next frame is drawn into the third
// buffer, never the one on screen.
RECOMP_PATCH void display_and_vsync(void) {
    u16 shown = recomp_get_reduced_input_lag() ? sRenderingFramebuffer : sRenderedFramebuffer;

    shader_survey_tick();

    profiler_log_thread5_time(BEFORE_DISPLAY_LISTS);
    osRecvMesg(&gGfxVblankQueue, &gMainReceivedMesg, OS_MESG_BLOCK);
    if (gGoddardVblankCallback != NULL) {
        gGoddardVblankCallback();
        gGoddardVblankCallback = NULL;
    }
    exec_display_list(&gGfxPool->spTask);
    profiler_log_thread5_time(AFTER_DISPLAY_LISTS);
    osRecvMesg(&gGameVblankQueue, &gMainReceivedMesg, OS_MESG_BLOCK);
    osViSwapBuffer((void *) PHYSICAL_TO_VIRTUAL(gPhysicalFramebuffers[shown]));
    profiler_log_thread5_time(THREAD5_END);
    osRecvMesg(&gGameVblankQueue, &gMainReceivedMesg, OS_MESG_BLOCK);
    if (++sRenderedFramebuffer == 3) {
        sRenderedFramebuffer = 0;
    }
    if (++sRenderingFramebuffer == 3) {
        sRenderingFramebuffer = 0;
    }
    gGlobalTimer++;
}

// Level of Detail (rendering_graph_node.c, the game's). A level-of-detail node draws its children only when the
// camera's distance to it is in its range: Mario's three models switch at 600 and 1600 units, and other models and
// parts of levels have ranges of their own. The distance is divided by the option's divisor, so High keeps each model
// to 4 times its distance and Highest always picks the nearest range (0 is in every nearest range the game has,
// including Mario's from -2048). Every one of Mario's models has the same skeleton and the same held-object node, so
// only what is drawn changes.
RECOMP_PATCH void geo_process_level_of_detail(struct GraphNodeLevelOfDetail *node) {
    Mtx *mtx = gMatStackFixed[gMatStackIndex];
    s16 distanceFromCam = -GET_HIGH_S16_OF_32(mtx->m[1][3]);
    s32 divisor = recomp_get_lod_divisor();

    if (divisor == 0) {
        distanceFromCam = 0;
    } else if (divisor != 1) {
        distanceFromCam /= divisor;
    }

    if (node->minDistance <= distanceFromCam && distanceFromCam < node->maxDistance) {
        if (node->node.children != 0) {
            geo_process_node_and_siblings(node->node.children);
        }
    }
}

// Cannon Reticle (area.c's render_game, patched in widescreen.c, calls this between the world and the HUD). While Mario
// aims the cannon (act_in_cannon, state 2: A fires) the game shows nothing of where the shot will go. The shot leaves
// along the barrel, Mario's facing (pitch faceAngle[0], yaw faceAngle[1]), and the cannon's camera sits at the barrel
// looking along it (update_in_cannon: its focus is 800 units out along that direction), so the shot's direction is the
// middle of the picture once the camera has settled (it starts above the barrel and drops in the first eight frames:
// sCannonYOffset). The dot is drawn in the world, not on the HUD: a perspective projection, at CANNON_DOT_DISTANCE
// straight ahead of the camera, which RT64's stereo gives the parallax of that distance in each eye, the one the sky
// and the far hills have, where the shot goes. On the HUD (the screen's plane) it would sit beside it in each eye by the
// separation. It is drawn without a depth test, over what is nearer, and it takes no part in the game: no object, no
// change to the camera or Mario, and the game's own display lists are the ones RT64 interpolates.
#define CANNON_DOT_DISTANCE 8000.0f
#define CANNON_DOT_SIDES 8
// The dot's radius as a share of the view's half height at that distance, from 45 degrees of field of view (the cannon
// camera's): 2.5 and 3.7 lines of the game's 240.
#define CANNON_DOT_CORE (0.4142f * 2.5f / 120.0f)
#define CANNON_DOT_EDGE (0.4142f * 3.7f / 120.0f)

static void cannon_dot_ring(Vtx *vtx, f32 radius, u8 shade) {
    s32 i;

    for (i = 0; i <= CANNON_DOT_SIDES; i++) {
        s16 x = 0;
        s16 y = 0;

        if (i > 0) {
            x = (s16) (sins((i - 1) << 13) * radius);
            y = (s16) (coss((i - 1) << 13) * radius);
        }
        vtx[i].v.ob[0] = x;
        vtx[i].v.ob[1] = y;
        vtx[i].v.ob[2] = (s16) -CANNON_DOT_DISTANCE;
        vtx[i].v.flag = 0;
        vtx[i].v.tc[0] = 0;
        vtx[i].v.tc[1] = 0;
        vtx[i].v.cn[0] = shade;
        vtx[i].v.cn[1] = shade;
        vtx[i].v.cn[2] = shade;
        vtx[i].v.cn[3] = 255;
    }
}

void cannon_dot_draw(void) {
    struct MarioState *m = gMarioState;
    f32 forward[3];
    f32 length;
    f32 pitchCos;
    f32 dirX, dirY, dirZ;
    Gfx *gfxStart;
    Gfx *gfx;
    Vtx *vtx;
    Mtx *projection;
    Mtx *view;
    u16 perspNorm;
    s32 i;

    if (!recomp_get_cannon_reticle() || m->action != ACT_IN_CANNON || m->actionState != 2) {
        return;
    }

    // Only once the camera looks along the shot (within a degree), so the dot is where the shot goes and not at a
    // picture's middle that is not on it.
    forward[0] = gLakituState.curFocus[0] - gLakituState.curPos[0];
    forward[1] = gLakituState.curFocus[1] - gLakituState.curPos[1];
    forward[2] = gLakituState.curFocus[2] - gLakituState.curPos[2];
    length = sqrtf(forward[0] * forward[0] + forward[1] * forward[1] + forward[2] * forward[2]);
    if (length < 1.0f) {
        return;
    }
    pitchCos = coss(m->faceAngle[0]);
    dirX = pitchCos * sins(m->faceAngle[1]);
    dirY = sins(m->faceAngle[0]);
    dirZ = pitchCos * coss(m->faceAngle[1]);
    if ((forward[0] * dirX + forward[1] * dirY + forward[2] * dirZ) / length < 0.9999f) {
        return;
    }

    vtx = alloc_display_list(sizeof(Vtx) * 2 * (CANNON_DOT_SIDES + 1));
    projection = alloc_display_list(sizeof(Mtx));
    view = alloc_display_list(sizeof(Mtx));
    gfxStart = alloc_display_list(sizeof(Gfx) * (16 + 2 * (CANNON_DOT_SIDES + 2)));
    if (vtx == NULL || projection == NULL || view == NULL || gfxStart == NULL) {
        return;
    }
    gfx = gfxStart;

    cannon_dot_ring(vtx, CANNON_DOT_EDGE * CANNON_DOT_DISTANCE, 0);
    cannon_dot_ring(vtx + CANNON_DOT_SIDES + 1, CANNON_DOT_CORE * CANNON_DOT_DISTANCE, 255);

    // The game's own projection (the cannon's field of view, the near and far planes of the level's camera), and a
    // view of nothing: the vertices are already where the camera sees them.
    guPerspective(projection, &perspNorm, 45.0f, 4.0f / 3.0f, 100.0f, 12800.0f, 1.0f);
    guMtxIdent(view);

    gDPPipeSync(gfx++);
    gSPClearGeometryMode(gfx++, G_ZBUFFER | G_LIGHTING | G_CULL_BOTH | G_FOG | G_TEXTURE_GEN);
    gSPSetGeometryMode(gfx++, G_SHADE);
    gSPTexture(gfx++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCycleType(gfx++, G_CYC_1CYCLE);
    gDPSetCombineMode(gfx++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gfx++, G_RM_AA_OPA_SURF, G_RM_AA_OPA_SURF2);
    gSPPerspNormalize(gfx++, perspNorm);
    gSPMatrix(gfx++, VIRTUAL_TO_PHYSICAL(projection), G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPMatrix(gfx++, VIRTUAL_TO_PHYSICAL(view), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);

    for (i = 0; i < 2; i++) {
        s32 k;

        gSPVertex(gfx++, VIRTUAL_TO_PHYSICAL(vtx + i * (CANNON_DOT_SIDES + 1)), CANNON_DOT_SIDES + 1, 0);
        for (k = 0; k < CANNON_DOT_SIDES; k++) {
            gSP1Triangle(gfx++, 0, 1 + k, 1 + ((k + 1) % CANNON_DOT_SIDES), 0);
        }
    }
    gSPEndDisplayList(gfx);

    gSPDisplayList(gDisplayListHead++, VIRTUAL_TO_PHYSICAL(gfxStart));
}
