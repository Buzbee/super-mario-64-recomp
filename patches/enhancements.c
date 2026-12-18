#include "patches.h"
#include "sm64.h"

#include "engine/graph_node.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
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
// aims the cannon (act_in_cannon, state 2: A fires) the game shows nothing of where the shot will go, and the shot is
// not a straight line: it leaves along the barrel at 100 units a frame and then falls (act_shot_from_cannon: apply_gravity
// takes 1 off its vertical speed each frame, down to -75), so it lands below where the barrel points. This marks that
// landing: the shot is stepped forward as the game does (act_in_cannon's launch, then perform_air_step's four quarter
// steps and the floor under each), to the first step at or below the floor, and a ring is drawn flat on the ground
// there, and a dotted line is drawn along the flight to it, so the way shows when the landing is out of the picture
// (aiming high looks up, and the shot comes down below it). Walls, ceilings and objects on the way are not looked at,
// so it is an estimate; a shot that leaves the level shows nothing.
//
// The ring is drawn in the world, not on the HUD: its vertices are carried into the camera's view with the game's own
// camera matrix (mtxf_lookat on the camera's position and focus, as geo_process_camera builds it) and drawn under a
// perspective projection with an identity view. RT64's stereo shifts a world projection per eye by the parallax of each
// point's depth, so the ring has the depth of the ground it lies on in 3D, where a HUD element would sit on the
// screen's plane. It is drawn without a depth test, over what is nearer. It takes no part in the game: no object, no
// change to the camera or Mario.
#define CANNON_LANDING_SIDES 12
#define CANNON_LANDING_FRAMES 600
// The flight's dotted line: a dot every CANNON_PATH_EVERY frames of the shot's flight, so the way to the landing shows
// when the landing itself is out of the picture (aiming high looks up, and the shot comes down below it).
#define CANNON_PATH_EVERY 3
#define CANNON_PATH_MAX 200
#define CANNON_PATH_BATCH 4
// The ring's radii on the ground, in game units (Mario's is 37).
#define CANNON_LANDING_CORE 55.0f
#define CANNON_LANDING_EDGE 85.0f

static s32 cannon_landing_point(struct MarioState *m, f32 landing[3], f32 path[][3], s32 *pathCount) {
    f32 pos[3];
    f32 vel[3];
    f32 pitchCos = coss(m->faceAngle[0]);
    f32 pitchSin = sins(m->faceAngle[0]);
    f32 yawSin = sins(m->faceAngle[1]);
    f32 yawCos = coss(m->faceAngle[1]);
    f32 floorHeight;
    struct Surface *floor;
    s32 frame;
    s32 i;

    *pathCount = 0;

    // act_in_cannon's launch.
    pos[0] = m->pos[0] + 120.0f * pitchCos * yawSin;
    pos[1] = m->pos[1] + 120.0f * pitchSin;
    pos[2] = m->pos[2] + 120.0f * pitchCos * yawCos;
    vel[0] = 100.0f * pitchCos * yawSin;
    vel[1] = 100.0f * pitchSin;
    vel[2] = 100.0f * pitchCos * yawCos;

    for (frame = 0; frame < CANNON_LANDING_FRAMES; frame++) {
        if ((frame % CANNON_PATH_EVERY) == 0 && *pathCount < CANNON_PATH_MAX) {
            path[*pathCount][0] = pos[0];
            path[*pathCount][1] = pos[1];
            path[*pathCount][2] = pos[2];
            (*pathCount)++;
        }
        for (i = 0; i < 4; i++) {
            pos[0] += vel[0] / 4.0f;
            pos[1] += vel[1] / 4.0f;
            pos[2] += vel[2] / 4.0f;

            floorHeight = find_floor(pos[0], pos[1], pos[2], &floor);
            if (floor == NULL) {
                return FALSE;
            }
            if (pos[1] <= floorHeight) {
                landing[0] = pos[0];
                landing[1] = floorHeight;
                landing[2] = pos[2];
                return TRUE;
            }
        }

        vel[1] -= 1.0f;
        if (vel[1] < -75.0f) {
            vel[1] = -75.0f;
        }
    }
    return FALSE;
}

// A point's place in the camera's view.
static void cannon_view_point(Mat4 view, f32 x, f32 y, f32 z, f32 out[3]) {
    out[0] = x * view[0][0] + y * view[1][0] + z * view[2][0] + view[3][0];
    out[1] = x * view[0][1] + y * view[1][1] + z * view[2][1] + view[3][1];
    out[2] = x * view[0][2] + y * view[1][2] + z * view[2][2] + view[3][2];
}

// The ring's vertices: the centre and CANNON_LANDING_SIDES around it, flat on the ground at the landing, in the
// camera's view. False when any is too near, behind the camera or too far for a vertex's 16 bits.
static s32 cannon_landing_ring(Vtx *vtx, Mat4 view, f32 landing[3], f32 radius, u8 shade) {
    s32 i;

    for (i = 0; i <= CANNON_LANDING_SIDES; i++) {
        f32 x = landing[0];
        f32 y = landing[1] + 6.0f;
        f32 z = landing[2];
        f32 vx, vy, vz;

        if (i > 0) {
            // (i - 1) twelfths of a turn.
            s16 angle = (s16) ((i - 1) * 0x10000 / CANNON_LANDING_SIDES);
            x += sins(angle) * radius;
            z += coss(angle) * radius;
        }
        vx = x * view[0][0] + y * view[1][0] + z * view[2][0] + view[3][0];
        vy = x * view[0][1] + y * view[1][1] + z * view[2][1] + view[3][1];
        vz = x * view[0][2] + y * view[1][2] + z * view[2][2] + view[3][2];
        if (vz > -150.0f || vz < -12000.0f || vx > 30000.0f || vx < -30000.0f || vy > 30000.0f || vy < -30000.0f) {
            return FALSE;
        }

        vtx[i].v.ob[0] = (s16) vx;
        vtx[i].v.ob[1] = (s16) vy;
        vtx[i].v.ob[2] = (s16) vz;
        vtx[i].v.flag = 0;
        vtx[i].v.tc[0] = 0;
        vtx[i].v.tc[1] = 0;
        vtx[i].v.cn[0] = shade;
        vtx[i].v.cn[1] = shade;
        vtx[i].v.cn[2] = shade;
        vtx[i].v.cn[3] = 255;
    }
    return TRUE;
}

void cannon_reticle_draw(void) {
    struct MarioState *m = gMarioState;
    f32 landing[3];
    f32 path[CANNON_PATH_MAX][3];
    s32 pathCount;
    s32 dots;
    s32 ringOk;
    Mat4 view;
    Gfx *gfxStart;
    Gfx *gfx;
    Vtx *vtx;
    Mtx *projection;
    Mtx *identity;
    u16 perspNorm;
    s32 i;

    if (!recomp_get_cannon_reticle() || m->action != ACT_IN_CANNON || m->actionState != 2) {
        return;
    }
    if (!cannon_landing_point(m, landing, path, &pathCount)) {
        return;
    }

    mtxf_lookat(view, gLakituState.pos, gLakituState.focus, 0);

    vtx = alloc_display_list(sizeof(Vtx) * (2 * (CANNON_LANDING_SIDES + 1) + 4 * CANNON_PATH_MAX));
    projection = alloc_display_list(sizeof(Mtx));
    identity = alloc_display_list(sizeof(Mtx));
    gfxStart = alloc_display_list(sizeof(Gfx) * (16 + 2 * (CANNON_LANDING_SIDES + 2)
                                                 + (CANNON_PATH_MAX / CANNON_PATH_BATCH + 1) * (1 + 2 * CANNON_PATH_BATCH)));
    if (vtx == NULL || projection == NULL || identity == NULL || gfxStart == NULL) {
        return;
    }
    // The ring may be out of the picture (behind the camera when aiming high); the dotted line is still drawn.
    ringOk = cannon_landing_ring(vtx, view, landing, CANNON_LANDING_EDGE, 0)
        && cannon_landing_ring(vtx + CANNON_LANDING_SIDES + 1, view, landing, CANNON_LANDING_CORE, 255);

    // The dots, each a small square facing the camera whose size grows with its distance, so it stays a few pixels.
    dots = 0;
    for (i = 0; i < pathCount; i++) {
        f32 v[3];
        f32 half;
        Vtx *d = vtx + 2 * (CANNON_LANDING_SIDES + 1) + 4 * dots;
        s32 k;

        cannon_view_point(view, path[i][0], path[i][1], path[i][2], v);
        if (v[2] > -150.0f || v[2] < -12000.0f || v[0] > 30000.0f || v[0] < -30000.0f || v[1] > 30000.0f
            || v[1] < -30000.0f) {
            continue;
        }
        half = -v[2] * 0.006f;
        if (half < 12.0f) {
            half = 12.0f;
        }
        for (k = 0; k < 4; k++) {
            d[k].v.ob[0] = (s16) (v[0] + ((k & 1) ? half : -half));
            d[k].v.ob[1] = (s16) (v[1] + ((k & 2) ? half : -half));
            d[k].v.ob[2] = (s16) v[2];
            d[k].v.flag = 0;
            d[k].v.tc[0] = 0;
            d[k].v.tc[1] = 0;
            d[k].v.cn[0] = 255;
            d[k].v.cn[1] = 255;
            d[k].v.cn[2] = 255;
            d[k].v.cn[3] = 255;
        }
        dots++;
    }
    if (!ringOk && dots == 0) {
        return;
    }
    gfx = gfxStart;

    // The game's projection (45 degrees of field of view, the level camera's near and far planes), and a view of
    // nothing: the vertices are already where the camera sees them.
    guPerspective(projection, &perspNorm, 45.0f, 4.0f / 3.0f, 100.0f, 12800.0f, 1.0f);
    guMtxIdent(identity);

    gDPPipeSync(gfx++);
    gSPClearGeometryMode(gfx++, G_ZBUFFER | G_LIGHTING | G_CULL_BOTH | G_FOG | G_TEXTURE_GEN);
    gSPSetGeometryMode(gfx++, G_SHADE);
    gSPTexture(gfx++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCycleType(gfx++, G_CYC_1CYCLE);
    gDPSetCombineMode(gfx++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gfx++, G_RM_AA_OPA_SURF, G_RM_AA_OPA_SURF2);
    gSPPerspNormalize(gfx++, perspNorm);
    gSPMatrix(gfx++, VIRTUAL_TO_PHYSICAL(projection), G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPMatrix(gfx++, VIRTUAL_TO_PHYSICAL(identity), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);

    for (i = 0; ringOk && i < 2; i++) {
        s32 k;

        gSPVertex(gfx++, VIRTUAL_TO_PHYSICAL(vtx + i * (CANNON_LANDING_SIDES + 1)), CANNON_LANDING_SIDES + 1, 0);
        for (k = 0; k < CANNON_LANDING_SIDES; k++) {
            gSP1Triangle(gfx++, 0, 1 + k, 1 + ((k + 1) % CANNON_LANDING_SIDES), 0);
        }
    }

    for (i = 0; i < dots; i += CANNON_PATH_BATCH) {
        s32 count = (dots - i < CANNON_PATH_BATCH) ? (dots - i) : CANNON_PATH_BATCH;
        s32 k;

        gSPVertex(gfx++, VIRTUAL_TO_PHYSICAL(vtx + 2 * (CANNON_LANDING_SIDES + 1) + 4 * i), 4 * count, 0);
        for (k = 0; k < count; k++) {
            gSP1Triangle(gfx++, 4 * k, 4 * k + 1, 4 * k + 2, 0);
            gSP1Triangle(gfx++, 4 * k + 1, 4 * k + 3, 4 * k + 2, 0);
        }
    }
    gSPEndDisplayList(gfx);

    gSPDisplayList(gDisplayListHead++, VIRTUAL_TO_PHYSICAL(gfxStart));
}
