#pragma once
#include "ue.h"
struct Draw { int32 mesh, first, count, mat, inst, n, flags, shader; float z; int32 prio; }; // flags: 1 mirrored, 2 two-sided
extern float GF[256]; extern int32 GI[64]; extern double GScreenW, GScreenH; void RenderFrame(double W, double H, int32 NumCsm, int32 CsmRes);
