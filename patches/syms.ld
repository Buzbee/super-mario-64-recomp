/* The natives the patches call: each address is a dummy N64Recomp turns into a call of the C function of that name
   (the runtime's <libultra function>_recomp, or src/game/recomp_api.cpp's). patches.h renames the libultra calls. */
__start = 0x80000000;

recomp_load_overlays = 0x8F000000;
osRecvMesg_recomp = 0x8F000004;
osPiStartDma_recomp = 0x8F000008;
osInvalDCache_recomp = 0x8F00000C;
recomp_yield = 0x8F000010;
recomp_get_aspect_ratio = 0x8F000014;
recomp_get_hud_aspect_ratio = 0x8F000018;
recomp_get_reduced_input_lag = 0x8F00001C;
recomp_get_lod_divisor = 0x8F000020;
osViSwapBuffer_recomp = 0x8F000024;
recomp_hires_font_scan = 0x8F000028;
recomp_get_draw_distance_scale = 0x8F00002C;
recomp_get_screen_border = 0x8F000030;
osMotorInit_recomp = 0x8F000034;
osMotorStart_recomp = 0x8F000038;
osMotorStop_recomp = 0x8F00003C;
recomp_get_stereo_cull_margin = 0x8F000040;
recomp_get_cannon_reticle = 0x8F000044;
recomp_set_stereo_menu_scene = 0x8F000048;
