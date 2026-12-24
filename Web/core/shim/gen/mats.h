#pragma once
enum { MatFloats = 36, NumShaders = 21 };
struct MatParam { const wchar_t* name; int at, n; float def[4]; }; struct MatDef { const wchar_t* name; int kind; bool two, noshadow; int num; MatParam p[16]; };
enum ShaderId { SH_Surface, SH_Paint, SH_PaintMatte, SH_Road, SH_Building, SH_Foliage, SH_Glass, SH_GlassClear, SH_Mirror, SH_Unlit, SH_Sign, SH_Glow, SH_Petal, SH_Rain, SH_RimBlur, SH_Skid, SH_Track, SH_Smoke, SH_Sky, SH_Water, SH_Wolf };
extern const MatDef GMatDefs[NumShaders];
