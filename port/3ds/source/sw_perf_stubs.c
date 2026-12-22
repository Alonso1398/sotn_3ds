// The shared MainGame timing code references the C3D profiling counters,
// which are defined in c3d_rasterizer.c (GPU builds only). The software
// renderer does not link that file; provide zeroed counters so software
// reference builds link and the counters are harmless.
unsigned long long g_Sotn3dsTUpdate, g_Sotn3dsTRender;
unsigned long long g_Sotn3dsTDrawOTag, g_Sotn3dsTEa7cc, g_Sotn3dsT1361;
unsigned g_Sotn3dsTFrameCount;
