"""Builds DRIFTR's materials, imports textures/audio and creates the map. Run with Scripts/BuildAssets.bat."""
import unreal, os, sys
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(ROOT, "SourceArt"); AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
only = [a for a in os.environ.get("DRIFTR_ONLY", "").split(",") if a]

def imp(name, **props):
    path = f"/Game/Gen/{name}"
    t = unreal.AssetImportTask(); f = [x for x in os.listdir(SRC) if x.startswith(name + ".")][0]
    t.filename = os.path.join(SRC, f); t.destination_path = "/Game/Gen"; t.destination_name = name
    t.automated = True; t.replace_existing = True; t.save = False
    AT.import_asset_tasks([t]); a = unreal.load_asset(path)
    for k, v in props.items(): a.set_editor_property(k, v)
    if isinstance(a, unreal.Texture2D): a.get_editor_property("asset_import_data").rename(None, unreal.find_package("/Engine/Transient")) # it holds the full path of the source file, user name and all
    EAL.save_loaded_asset(a, False); return a

CT = unreal.CustomMaterialOutputType
FT = {1: CT.CMOT_FLOAT1, 2: CT.CMOT_FLOAT2, 3: CT.CMOT_FLOAT3, 4: CT.CMOT_FLOAT4}
MP = unreal.MaterialProperty

class Mat:
    def __init__(s, name, blend=None, shading=None, domain=None, two=False, usage=(), **props):
        path = f"/Game/Gen/{name}"
        if EAL.does_asset_exist(path): m = unreal.load_asset(path); MEL.delete_all_material_expressions(m)
        else: m = AT.create_asset(name, "/Game/Gen", unreal.Material, unreal.MaterialFactoryNew())
        s.m, s.y = m, 0
        if domain: m.set_editor_property("material_domain", domain)
        if blend: m.set_editor_property("blend_mode", blend)
        if shading: m.set_editor_property("shading_model", shading)
        m.set_editor_property("two_sided", two)
        for k, v in props.items(): m.set_editor_property(k, v)
        for u in usage: MEL.set_material_usage(m, u)
    def e(s, cls, **p):
        s.y += 90; x = MEL.create_material_expression(s.m, getattr(unreal, "MaterialExpression" + cls), -900, s.y)
        for k, v in p.items(): x.set_editor_property(k, v)
        return x
    def sc(s, n, v): return s.e("ScalarParameter", parameter_name=n, default_value=v)
    def vc(s, n, *v): return s.e("VectorParameter", parameter_name=n, default_value=unreal.LinearColor(*v))
    def tex(s, n, t): return s.e("TextureObjectParameter", parameter_name=n, texture=t, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR if t == NOISE else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    def custom(s, code, inputs, out=3, extra=None):
        c = MEL.create_material_expression(s.m, unreal.MaterialExpressionCustom, -350, s.y)
        L = []
        for n in inputs: i = unreal.CustomInput(); i.set_editor_property("input_name", n); L.append(i)
        c.set_editor_property("inputs", L); c.set_editor_property("output_type", FT[out]); c.set_editor_property("code", code)
        if extra:
            O = []
            for n, k in extra.items(): o = unreal.CustomOutput(); o.set_editor_property("output_name", n); o.set_editor_property("output_type", FT[k]); O.append(o)
            c.set_editor_property("additional_outputs", O)
        for n, v in inputs.items():
            src, pin = v if isinstance(v, tuple) else (v, "")
            if not MEL.connect_material_expressions(src, pin, c, n): unreal.log_error(f"DRIFTR connect failed {s.m.get_name()} {n} {pin}")
        return c
    def out(s, prop, x, pin=""):
        if not MEL.connect_material_property(x, pin, prop): unreal.log_error(f"DRIFTR property failed {s.m.get_name()} {prop} {pin}")
    def done(s):
        MEL.recompile_material(s.m); EAL.save_loaded_asset(s.m, False); unreal.log(f"DRIFTR material {s.m.get_name()}")

U = unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES
UNLIT, MASK, TRANS, ADD = unreal.MaterialShadingModel.MSM_UNLIT, unreal.BlendMode.BLEND_MASKED, unreal.BlendMode.BLEND_TRANSLUCENT, unreal.BlendMode.BLEND_ADDITIVE
TS = unreal.TextureCompressionSettings
if not only or "tex" in only:
    for k in range(40):
        if os.path.exists(os.path.join(SRC, f"T_Map_{k // 5}_{k % 5}.png")): imp(f"T_Map_{k // 5}_{k % 5}", lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, never_stream=True)
    imp("T_SignsV"); imp("T_SignsH"); imp("T_Gantry"); imp("T_Wolf"); imp("T_Polska"); imp("T_Noise", srgb=False, compression_settings=TS.TC_VECTOR_DISPLACEMENTMAP)
    imp("S_NightRun", looping=True); imp("S_InkGarage", looping=True)
if not EAL.does_asset_exist("/Game/Gen/MPC_World"):   # one switch for snow on everything that stands still
    pc = AT.create_asset("MPC_World", "/Game/Gen", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew()); sp = unreal.CollectionScalarParameter(); sp.set_editor_property("parameter_name", "Snow"); sp.set_editor_property("default_value", 0.0); pc.set_editor_property("scalar_parameters", [sp]); EAL.save_loaded_asset(pc, False)
MPC = unreal.load_asset("/Game/Gen/MPC_World")
if not only or "rain" in only:
    # Rain. The mesh is a heap of quads; UV0 and UV1.x say where in its box a drop hangs, colour R/G which corner of the streak this is, B which of three boxes.
    # Boxes repeat endlessly and move with the camera, so there is rain wherever one looks and however fast one drives (see ADriftWorld::Weather)
    m = Mat("M_Rain", blend=TRANS, shading=UNLIT, two=True, translucency_pass=unreal.MaterialTranslucencyPass.MTP_AFTER_MOTION_BLUR); vc = m.e("VertexColor")
    w = m.custom("""
int k = (int)(B * 2 + 0.5); float3 box = (k == 0 ? float3(1600, 1600, 1600) : (k == 1 ? float3(4500, 4500, 3000) : float3(13000, 13000, 6000)));
float3 q = (frac(float3(UV.xy, UW.x) + (k == 0 ? S0.xyz : (k == 1 ? S1.xyz : S2.xyz))) - 0.5) * box; float d = max(length(q), 1);
float3 a = normalize(V.xyz); float3 s = cross(a, q / d); s /= max(length(s), 0.05);
float wd = max(0.35, d * Px);                       // never thinner than the screen can show
float ln = clamp(length(V.xyz) * Shut, 40, 150) * (k == 2 ? 1.6 : 1);
return q + s * (R - 0.5) * wd * 2 + a * (G - 0.5) * ln;""", dict(UV=m.e("TextureCoordinate"), UW=m.e("TextureCoordinate", coordinate_index=1), R=(vc, "R"), G=(vc, "G"), B=(vc, "B"), S0=m.vc("S0", 0, 0, 0, 0), S1=m.vc("S1", 0, 0, 0, 0), S2=m.vc("S2", 0, 0, 0, 0), V=m.vc("Vel", 0, 0, -1100, 0), Px=m.sc("Px", .0011), Shut=m.sc("Shut", .05)))
    m.out(MP.MP_WORLD_POSITION_OFFSET, w)
    o = m.custom("""
int k = (int)(B * 2 + 0.5); float box = k == 0 ? 1600 : (k == 1 ? 3000 : 6000); float d = length(WP - CP), r = d / box;
float f = smoothstep(120, 260, d) * smoothstep(k == 2 ? 1.05 : 0.60, k == 2 ? 0.55 : 0.40, r) * (k == 0 ? 1 : smoothstep(0.10, 0.22, r));   // each box takes over where the smaller one ends
f *= saturate((SD - PD) * 0.1);   // this late pass has no depth test of its own: hide what is behind the car, the dashboard, a wall
return saturate(f * (1 - abs(2 * R - 1)) * sin(3.14159 * saturate(G)) * Alpha * (k == 0 ? 1 : (k == 1 ? 0.8 : 0.55)));""", dict(SD=m.e("SceneDepth"), PD=m.e("PixelDepth"), WP=m.e("WorldPosition"), CP=m.e("CameraPositionWS"), R=(vc, "R"), G=(vc, "G"), B=(vc, "B"), Alpha=m.sc("Alpha", .5)), 1)
    m.out(MP.MP_OPACITY, o); m.out(MP.MP_EMISSIVE_COLOR, m.vc("Tint", .6, .7, .8, 1)); m.done()
def world_snow(m): return m.e("CollectionParameter", collection=MPC, parameter_name="Snow")
NOISE, SV, SH = (unreal.load_asset(f"/Game/Gen/{n}") for n in ("T_Noise", "T_SignsV", "T_SignsH"))

def surface():
    m = Mat("M_Surface", usage=[U]); vc = m.e("VertexColor")
    c = m.custom("""
float3 p = WP * 0.0011; float3 an = abs(N);
float2 uv = an.z > 0.6 ? p.xy : (an.x > an.y ? p.yz : p.xz);
float4 n = Texture2DSample(Noise, NoiseSampler, uv), n2 = Texture2DSample(Noise, NoiseSampler, uv * 0.17), n3 = Texture2DSample(Noise, NoiseSampler, uv * 5.3);
float v = (n2.r - 0.5) * 0.9 + (n.r - 0.5) * 0.45 + (n3.b - 0.5) * 0.35;                      // broad wear, mid tone, fine grain
float3 b = VC * Tint.rgb * (1 + v * Grain * 0.75); b *= 1 + (R - 0.5) * RandomTint;
b = lerp(b, b * float3(0.94, 0.97, 1.06), saturate(n2.a) * Grain * 0.5);
Em = VC * VA * Emis; Ro = saturate(Rough + (n.r - 0.5) * 0.25 * Grain);
// Snow lies on whatever faces the sky. Own below zero: as much as the world has. Otherwise this thing keeps its own count
float sn = Own < -0.5 ? Snow * smoothstep(0.50, 0.80, N.z + (n.r - 0.5) * 0.35) : smoothstep(1.02 - Own * 0.55, 1.10 - Own * 0.45, N.z) * step(0.01, Own);
b = lerp(b, float3(0.70, 0.75, 0.83) * (0.90 + 0.2 * n3.b), sn); Em *= 1 - sn; Ro = lerp(Ro, 0.8, sn); Mt = Metal * (1 - sn);
return saturate(b);""", dict(WP=m.e("WorldPosition"), N=m.e("VertexNormalWS"), VC=vc, VA=(vc, "A"), Noise=m.tex("Noise", NOISE), Tint=m.vc("Tint", 1, 1, 1, 1),
        Grain=m.sc("Grain", 0.6), R=m.e("PerInstanceRandom"), RandomTint=m.sc("RandomTint", 0.3), Emis=m.sc("Emis", 6), Rough=m.sc("Rough", 0.8), Snow=world_snow(m), Own=m.sc("Own", -1), Metal=m.sc("Metal", 0)), 3, dict(Em=3, Ro=1, Mt=1))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_EMISSIVE_COLOR, c, "Em"); m.out(MP.MP_ROUGHNESS, c, "Ro"); m.out(MP.MP_METALLIC, c, "Mt"); m.out(MP.MP_SPECULAR, m.sc("Spec", 0.45)); m.done()

def rimblur():
    # A rim turning too fast to see its spokes. Fade brings it in over them, dithered from frame to frame
    m = Mat("M_RimBlur", blend=MASK); vc = m.e("VertexColor")
    c = m.custom("""
float2 px = Parameters.SvPosition.xy + 5.588238 * (View.StateFrameIndexMod8 % 8);
Op = Fade > 0.995 ? 1 : step(frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715)))) + 0.002, Fade);
return saturate(VC * Tint.rgb);""", dict(VC=vc, Tint=m.vc("Tint", 1, 1, 1, 1), Fade=m.sc("Fade", 1)), 3, dict(Op=1))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_OPACITY_MASK, c, "Op"); m.out(MP.MP_ROUGHNESS, m.sc("Rough", 0.4)); m.out(MP.MP_METALLIC, m.sc("Metal", 0.5)); m.done()

def road():
    m = Mat("M_Road"); lot = m.vc("Lot", 0, 0, 40, 30)
    c = m.custom("""
float2 P = WP.xy * 0.01; float2 q = UV;
float4 n = Texture2DSample(Noise, NoiseSampler, P * 0.11), n2 = Texture2DSample(Noise, NoiseSampler, P * 0.013), n3 = Texture2DSample(Noise, NoiseSampler, P * 0.6);
float wear = smoothstep(0.26, 0.46, n3.r * 0.6 + n.b * 0.4); float4 ag = Texture2DSample(Noise, NoiseSampler, P * 2.9);
float3 b = lerp(float3(0.040, 0.041, 0.043), float3(0.066, 0.066, 0.067), smoothstep(0.30, 0.70, n2.r * 0.5 + n.r * 0.5)) * (0.70 + 0.35 * n3.b + 0.30 * ag.b);
float ln = 0; float3 lc = float3(0.82, 0.82, 0.80);
// How much of what one pixel sees is painted, measured across and along the road separately: seen flat from far away a pixel is metres long but only centimetres wide
float2 fq = max(0.015, fwidth(q)), fw = max(0.015, fwidth(P));
#define BAND(x, w, f) saturate((min((x) + (f) * 0.5, (w)) - max((x) - (f) * 0.5, -(w))) / (f))
#define RUN(t, d) (floor(t) * (d) + min(frac(t), (d)))
#define DASH(t, d, f) ((RUN((t) + (f) * 0.5, d) - RUN((t) - (f) * 0.5, d)) / (f))
if (Mode < 0.5) {
  float r = abs(abs(q.x) - 1.9); b *= lerp(0.80, 1, smoothstep(0.1, 0.8, r));          // polished wheel paths
  ln = BAND(abs(q.x) - (Half - 0.35), 0.075, fq.x);
  float ce = BAND(q.x, 0.075, fq.x); if (ce > ln) { lc = float3(0.85, 0.50, 0.08); ln = ce; }
} else if (Mode > 2.5) {
  // A Polish side street: white paint, a dashed centre, squares of newer asphalt and the odd pothole
  ln = max(BAND(abs(q.x) - (Half - 0.40), 0.06, fq.x), BAND(q.x, 0.06, fq.x) * DASH(q.y / 6, 0.34, fq.y / 6));
  float2 pc = floor(float2(q.x / 2.4 + 9, q.y / 5.5)), pf = frac(float2(q.x / 2.4 + 9, q.y / 5.5)); float3 ph = frac(sin(float3(dot(pc, float2(12.98, 78.23)), dot(pc, float2(39.3, 11.1)), dot(pc, float2(73.1, 52.7)))) * 43758.5);
  float2 pe = abs(pf - 0.5) * 2; float pt = step(0.78, ph.x) * step(pe.x, 0.55 + 0.4 * ph.y) * step(pe.y, 0.35 + 0.6 * ph.z); b *= lerp(1, 0.62, pt); ln *= 1 - pt * 0.8;
  float ho = step(0.93, ph.y) * smoothstep(0.62, 0.45, length((pf - 0.5) * float2(2.4, 5.5)) + (n3.r - 0.5) * 0.5); b = lerp(b, float3(0.030, 0.026, 0.022), ho); ln *= 1 - ho;
  float cr = smoothstep(0.030, 0.0, abs(n.g - 0.5)) * smoothstep(0.45, 0.6, n2.b); b *= 1 - 0.5 * cr;
} else if (Mode < 1.5) {
  float2 g = frac((P + Pitch * 0.5) / Pitch) * Pitch - Pitch * 0.5; float2 a = abs(g);   // distance to street centres
  bool sx = a.y < Half, sy = a.x < Half, cross = sx && sy;
  if (!cross) {
    float2 k = sx ? float2(g.x, g.y) : float2(g.y, g.x);                                 // k.x along, k.y across
    float al = abs(k.x) - Half; float2 fk = sx ? fw : fw.yx;
    ln = max(BAND(abs(k.y) - (Half - 0.4), 0.08, fk.y), BAND(k.y, 0.08, fk.y) * step(6, al) * DASH(k.x / 8, 0.6, fk.x / 8));
    ln = max(ln, (al > 0.9 && al < 4.2) ? DASH(k.y / 0.9, 0.5, fk.y / 0.9) * step(abs(k.y), Half - 0.6) : 0);   // zebra
    ln = max(ln, BAND(al - 5.2, 0.2, fk.x) * step(0, k.y * sign(k.x)) * step(abs(k.y), Half - 0.4));
  }
} else {
  float2 g = P - Lot.xy;                                                                 // painted bays in two blocks
  float row = abs(abs(g.y) - LotA);
  if (abs(g.x) < Lot.z) { ln = DASH((g.x + 0.06) / 2.8, 0.12 / 2.8, fw.x / 2.8) * BAND(row, 5.2, fw.y); ln = max(ln, BAND(row, 0.06, fw.y)); }
}
ln *= lerp(0.35, 1, wear) * 0.92;
b = lerp(b, lc, ln);
float pud = Wet * smoothstep(0.50 - 0.10 * Wet, 0.68 - 0.08 * Wet, n2.r * 0.62 + n.r * 0.38);
b *= lerp(1, 0.55, Wet) * lerp(1, 0.6, pud);
Ro = lerp(lerp(0.78 + 0.15 * (ag.b - 0.5), 0.40 + 0.2 * (ag.b - 0.5), Wet), 0.05, pud);
if (Snow > 0.01) {
  // Snow over the road, thin where the traffic runs
  float rut = 0; if (Mode < 0.5 || Mode > 2.5) rut = 1 - smoothstep(0.12, 0.50, abs(abs(frac(q.x / 3.7) - 0.5) * 3.7 - 0.8) + (n3.r - 0.5) * 0.35);
  float bare = saturate(rut * (0.20 + 1.1 * n.r) + smoothstep(0.62, 0.80, n2.r * 0.6 + n.r * 0.4) * 0.35);
  b = lerp(b, lerp(float3(0.62, 0.67, 0.76), b * 1.5 + 0.10, bare * 0.75) * (0.92 + 0.16 * n3.b), Snow); Ro = lerp(Ro, 0.72 - 0.25 * bare, Snow);
}
return b;""", dict(WP=m.e("WorldPosition"), UV=m.e("TextureCoordinate"), Noise=m.tex("Noise", NOISE), Mode=m.sc("Mode", 0), Half=m.sc("Half", 4.2), Pitch=m.sc("Pitch", 88),
        Wet=m.sc("Wet", 0), Lot=lot, LotA=(lot, "A"), Snow=world_snow(m)), 3, dict(Ro=1))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_ROUGHNESS, c, "Ro"); m.out(MP.MP_SPECULAR, m.sc("Spec", 0.5)); m.done()

def building():
    m = Mat("M_Building", usage=[U]); vc = m.e("VertexColor")
    c = m.custom("""
float3 P = WP * 0.01; float3 an = abs(N); float R2 = frac(R * 7.31);
float3 wall = lerp(ColA.rgb, ColB.rgb, frac(R * 3.7)) * (0.75 + 0.5 * R2);
Em = 0; Ro = 0.8;
float4 n = Texture2DSample(Noise, NoiseSampler, P.xy * 0.03 + P.z * 0.021);
if (an.z > 0.7) return lerp(wall * 0.5 * (0.8 + 0.4 * n.r), float3(0.70, 0.75, 0.83), Snow);
float u = an.x > an.y ? P.y : P.x; float fw = lerp(1.5, 3.4, frac(R * 5.3)), fh = 3.3;
float2 c = float2(u / fw, P.z / fh); float2 id = floor(c), f = frac(c);
float3 h = frac(sin(float3(dot(id, float2(12.98, 78.23)) + R * 91, dot(id, float2(39.34, 11.13)) + R * 37, dot(id, float2(73.1, 52.7)) + R * 53)) * 43758.5);
float ribbon = step(0.72, R2); float2 lo = lerp(float2(0.16, 0.24), float2(0.02, 0.32), ribbon), hi = 1 - float2(lo.x, 0.16);
float win = step(lo.x, f.x) * step(f.x, hi.x) * step(lo.y, f.y) * step(f.y, hi.y) * step(1, id.y);
wall *= lerp(1, 0.72, step(f.y, 0.07)) * (0.85 + 0.3 * n.r);
if (win > 0.5) {
  float on = step(1 - Lit, h.x); float3 w = h.y < 0.68 ? float3(1.0, 0.72, 0.42) : float3(0.78, 0.90, 1.0);
  float cur = lerp(1, 0.55, step(h.z, f.x) * step(0.5, h.y));                              // half-drawn curtains
  float shade = 0.65 + 0.35 * smoothstep(0.1, 0.9, f.y);
  Em = w * on * cur * shade * Emis * (0.35 + 0.65 * h.z); Ro = 0.12;
  float gl = 0.35 + 0.3 * f.y;
  return lerp(Glass.rgb * 0.5, Glass.rgb, gl * 0.8 + 0.2);
}
return wall;""", dict(WP=m.e("WorldPosition"), N=m.e("VertexNormalWS"), R=m.e("PerInstanceRandom"), Noise=m.tex("Noise", NOISE), ColA=m.vc("ColA", .15, .155, .17, 1), ColB=m.vc("ColB", .30, .27, .245, 1),
        Glass=m.vc("Glass", .035, .045, .06, 1), Lit=m.sc("Lit", 0.42), Emis=m.sc("Emis", 2.2), Snow=world_snow(m)), 3, dict(Em=3, Ro=1))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_EMISSIVE_COLOR, c, "Em"); m.out(MP.MP_ROUGHNESS, c, "Ro"); m.done()

def foliage():
    m = Mat("M_Foliage", blend=MASK, two=True, usage=[U]); vc = m.e("VertexColor"); wp = m.e("WorldPosition")
    c = m.custom("""
float3 p = WP * 0.0052; float2 uv = p.xy + p.z * float2(0.71, 0.53) + R * 7;
float4 n = Texture2DSample(Noise, NoiseSampler, uv), n2 = Texture2DSample(Noise, NoiseSampler, uv * 0.31), n3 = Texture2DSample(Noise, NoiseSampler, uv * 2.7);
float f = abs(dot(normalize(N), normalize(V)));
Op = VA > 0.5 ? 1 : saturate(f * 1.35 + (n.g - 0.45) * 0.9 + (n3.r - 0.5) * 0.9);
float up = saturate(N.z * 0.5 + 0.5 + (n.r - 0.5) * 0.7 + (n3.r - 0.5) * 0.7);
float3 b = VC * lerp(0.42, 1.18, smoothstep(0.15, 0.95, up)); b = lerp(b, b * float3(1.18, 1.08, 0.72), smoothstep(0.5, 0.75, n2.r) * 0.6);
b *= 1 + (R - 0.5) * 0.4; return lerp(b, float3(0.70, 0.75, 0.83), Snow * smoothstep(0.52, 0.78, up));""", dict(Snow=world_snow(m), WP=wp, N=m.e("VertexNormalWS"), V=m.e("CameraVectorWS"), VC=vc, VA=(vc, "A"), R=m.e("PerInstanceRandom"), Noise=m.tex("Noise", NOISE)), 3, dict(Op=1))
    w = m.custom("float s = Time * 1.3 + dot(WP.xy, float2(0.0021, 0.0017)) + R * 6; float k = VA > 0.5 ? 0 : 1; return float3(sin(s) + 0.4 * sin(s * 2.7), cos(s * 0.8), 0.4 * sin(s * 1.9)) * 4 * k;",
        dict(WP=wp, Time=m.e("Time"), R=m.e("PerInstanceRandom"), VA=(vc, "A")))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_OPACITY_MASK, c, "Op"); m.out(MP.MP_WORLD_POSITION_OFFSET, w); m.out(MP.MP_ROUGHNESS, m.sc("Rough", 0.85)); m.out(MP.MP_SPECULAR, m.sc("Spec", 0.2)); m.done()

def paint():
    paint_as("M_Paint", unreal.MaterialShadingModel.MSM_CLEAR_COAT); paint_as("M_PaintMatte", None)   # lacquered and satin versions
def paint_as(name, shading):
    m = Mat(name, shading=shading)
    c = m.custom("""
// UV0 = body-space (x, z) in metres, UV1 = (y, unused). Liveries are drawn mathematically.
float x = UV.x, z = UV.y, y = UV1.x, a = 0; int k = (int)(Pattern + 0.5);
float w = max(0.004, fwidth(x) + fwidth(z));
#define EDGE(e, v) smoothstep(e - w, e + w, v)
if (k == 1) a = 1 - EDGE(0.60 + 0.02 * x, z);                                                // lower two-tone
else if (k == 2) { float s = abs(abs(y) - 0.24); a = (1 - EDGE(0.13, s)) * EDGE(0.62, z); }  // twin stripes
else if (k == 3) { float t = x * 0.9 + z * 1.1; a = EDGE(0.05, t) * (1 - EDGE(0.42, t)) + EDGE(0.50, t) * (1 - EDGE(0.58, t)); }   // diagonal bands
else if (k == 4) { float2 g = float2(x, z * 1.15 + abs(y) * 0.6) / 0.11; g.x += 0.5 * (frac(floor(g.y) * 0.5) * 2); float2 q = abs(frac(g) - 0.5); float d = max(q.x, q.y); a = step(d, 0.46 * smoothstep(0.9, -1.6, x)); }   // fading blocks
else if (k == 5) a = EDGE(-0.15 + z * 0.45, -x);                                             // front and rear split
else if (k == 6) { float t = z - 0.50 - 0.16 * sin(x * 1.25 + 0.4); a = 1 - EDGE(0.0, abs(t) - 0.07); a = max(a, 1 - EDGE(0.012, abs(t + 0.115))); }   // side sweep
else if (k == 7) { a = EDGE(0.5, frac((x - z * 0.6) * 1.6)) * (1 - EDGE(0.66, z)) * EDGE(0.30, z) * (1 - EDGE(0.2, x)); }   // shards
float3 b = lerp(C1.rgb, C2.rgb, saturate(a));
float fr = pow(1 - saturate(dot(normalize(N), normalize(V))), 2.0);
b = lerp(b, lerp(b, Pearl.rgb, 0.75), fr * PearlAmt); b *= lerp(1.0, 0.72, fr * saturate(Metal * 1.4));   // metallic falloff
Ro = Rough; float sn = smoothstep(1.02 - Own * 0.55, 1.10 - Own * 0.45, NV.z + (Texture2DSample(Noise, NoiseSampler, float2(x, y) * 0.45).r - 0.5) * 0.22) * step(0.01, Own);
b = lerp(b, float3(0.70, 0.75, 0.83), sn); Ro = lerp(Ro, 0.85, sn); Mt = Metal * (1 - sn);   // snow that has settled on the car
return b;""", dict(UV=m.e("TextureCoordinate"), UV1=m.e("TextureCoordinate", coordinate_index=1), N=m.e("PixelNormalWS"), V=m.e("CameraVectorWS"), Noise=m.tex("Noise", NOISE), C1=m.vc("C1", .8, .05, .1, 1), C2=m.vc("C2", .02, .02, .03, 1),
        Pearl=m.vc("Pearl", .2, .4, 1, 1), PearlAmt=m.sc("PearlAmt", 0), Pattern=m.sc("Pattern", 0), Rough=m.sc("Rough", .4), Metal=m.sc("Metal", 0.15), Own=m.sc("Own", 0), NV=m.e("VertexNormalWS")), 3, dict(Ro=1, Mt=1))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_ROUGHNESS, c, "Ro"); m.out(MP.MP_METALLIC, c, "Mt")
    m.done()

def glass():
    m = Mat("M_Glass")
    c = m.custom("float f = pow(1 - saturate(dot(normalize(N), normalize(V))), 4); Em = Sky.rgb * f * 0.10; return float3(0.012, 0.014, 0.017);", dict(N=m.e("PixelNormalWS"), V=m.e("CameraVectorWS"), Sky=m.vc("Sky", .5, .7, .9, 1)), 3, dict(Em=3))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_EMISSIVE_COLOR, c, "Em"); m.out(MP.MP_ROUGHNESS, m.sc("Rough", .03)); m.out(MP.MP_SPECULAR, m.sc("Spec", 0.9)); m.done()

def glassclear():
    m = Mat("M_GlassClear", blend=TRANS, translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)   # car windows you can see through
    c = m.custom("float f = pow(1 - saturate(dot(normalize(N), normalize(V))), 3); Em = Sky.rgb * f * 0.16; Op = lerp(0.46, 0.93, f); float sn = smoothstep(1.05 - Own * 0.42, 1.14 - Own * 0.36, N.z) * step(0.01, Own); Op = lerp(Op, 0.97, sn); Em *= 1 - sn; Ro = lerp(Rough, 0.85, sn); return lerp(float3(0.010, 0.012, 0.014), float3(0.70, 0.75, 0.83), sn);", dict(Own=m.sc("Own", 0), Rough=m.sc("Rough", .03), N=m.e("PixelNormalWS"), V=m.e("CameraVectorWS"), Sky=m.vc("Sky", .5, .7, .9, 1)), 3, dict(Em=3, Op=1, Ro=1))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_EMISSIVE_COLOR, c, "Em"); m.out(MP.MP_OPACITY, c, "Op"); m.out(MP.MP_ROUGHNESS, c, "Ro"); m.out(MP.MP_SPECULAR, m.sc("Spec", 0.9)); m.done()

def mirror():
    m = Mat("M_Mirror", shading=UNLIT)
    c = m.custom("return max(0, Texture2DSample(Tex, TexSampler, UV).rgb) * Gain * float3(0.88, 0.92, 0.95);", dict(UV=m.e("TextureCoordinate"), Tex=m.tex("Tex", unreal.load_asset("/Game/Gen/T_SignsH")), Gain=m.sc("Gain", 1)))
    m.out(MP.MP_EMISSIVE_COLOR, c); m.done()

def unlit():
    m = Mat("M_Unlit", shading=UNLIT, two=True, usage=[U]); vc = m.e("VertexColor")
    c = m.custom("return VC * Tint.rgb * Glow * (1 - Flick * step(0.93, frac(sin(floor(T * 14) + R * 77) * 437.5)));", dict(VC=vc, Tint=m.vc("Tint", 1, 1, 1, 1), Glow=m.sc("Glow", 1), T=m.e("Time"), R=m.e("PerInstanceRandom"), Flick=m.sc("Flicker", 0)))
    m.out(MP.MP_EMISSIVE_COLOR, c); m.done()
    m = Mat("M_Sign", shading=UNLIT, two=True)
    c = m.custom("float3 t = Texture2DSample(Tex, TexSampler, UV).rgb; float k = Flick * step(0.965, frac(sin(floor(T * 11) + floor(WP.x * 0.002) * 3.1 + floor(WP.y * 0.002) * 7.7) * 437.5)); return t * Glow * (1 - 0.7 * k);",
        dict(Tex=m.tex("Tex", SH), UV=m.e("TextureCoordinate"), T=m.e("Time"), WP=m.e("WorldPosition"), Glow=m.sc("Glow", 3), Flick=m.sc("Flick", 1)))
    m.out(MP.MP_EMISSIVE_COLOR, c); m.done()
    m = Mat("M_Glow", blend=ADD, shading=UNLIT, two=True, usage=[U]); vc = m.e("VertexColor")
    c = m.custom("float a = VA * VA; return VC * a * Glow * Tint.rgb;", dict(VC=vc, VA=(vc, "A"), Glow=m.sc("Glow", 1), Tint=m.vc("Tint", 1, 1, 1, 1))); m.out(MP.MP_EMISSIVE_COLOR, c); m.done()
    m = Mat("M_Petal", blend=TRANS, shading=UNLIT, two=True, usage=[U]); m.out(MP.MP_EMISSIVE_COLOR, m.vc("Tint", 1, 1, 1, 1)); m.out(MP.MP_OPACITY, m.sc("Alpha", 0.85)); m.done()
    m = Mat("M_Skid", blend=TRANS, shading=UNLIT, two=True); vc = m.e("VertexColor")
    o = m.custom("float n = Texture2DSample(Noise, NoiseSampler, float2(UV.x * 0.7, UV.y * 0.05)).b; float e = smoothstep(0, 0.12, UV.x) * smoothstep(1, 0.88, UV.x); return saturate(VA * e * (0.55 + 0.75 * n));", dict(Noise=m.tex("Noise", NOISE), UV=m.e("TextureCoordinate"), VA=(vc, "A")), 1)
    m.out(MP.MP_EMISSIVE_COLOR, vc); m.out(MP.MP_OPACITY, o); m.done()

def wolf():
    # Reflective sticker film: sends light back to where it came from, with tiny prisms that glint as the angle changes. Road signs use it too
    m = Mat("M_Wolf", blend=MASK); t = m.tex("Tex", unreal.load_asset("/Game/Gen/T_Wolf"))
    c = m.custom("""
float4 t = Texture2DSample(Tex, TexSampler, UV); Op = t.a; float3 v = normalize(Cam - WP); float d = length(Cam - WP) * 0.01;
float2 g = UV * Prisms; g.x += 0.5 * frac(floor(g.y) * 0.5) * 2; float2 id = floor(g), f = abs(frac(g) - 0.5);
float3 h = frac(sin(float3(dot(id, float2(12.98, 78.23)), dot(id, float2(39.3, 11.1)), dot(id, float2(73.1, 52.7)))) * 43758.5) - 0.5;
float near = saturate(1.6 - d * 0.10), back = pow(saturate(dot(normalize(N), v)), 0.6), gl = pow(saturate(dot(normalize(N + h * 0.9), v)), 60);
float cell = lerp(1, 0.80 + 0.35 * step(max(f.x, f.y), 0.42), near);
Em = t.rgb * Glow * cell * (back * saturate(1.25 - d * 0.011) + gl * 2.5 * near);
return t.rgb * cell;""", dict(Tex=t, UV=m.e("TextureCoordinate"), N=m.e("VertexNormalWS"), WP=m.e("WorldPosition"), Cam=m.e("CameraPositionWS"), Prisms=m.sc("Prisms", 64), Glow=m.sc("Glow", 0)), 3, dict(Op=1, Em=3))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_OPACITY_MASK, c, "Op"); m.out(MP.MP_EMISSIVE_COLOR, c, "Em"); m.out(MP.MP_ROUGHNESS, m.sc("Rough", 0.18)); m.out(MP.MP_SPECULAR, m.sc("Spec", 0.8)); m.done()

def track():
    # What a tyre leaves in snow: a pressed tread between two little banks
    m = Mat("M_Track", blend=MASK, two=True); vc = m.e("VertexColor")
    c = m.custom("""
float x = UV.x, y = UV.y; float n = Texture2DSample(Noise, NoiseSampler, float2(x * 0.3, y * 0.21)).r;
float core = smoothstep(0.10, 0.19, x + (n - 0.5) * 0.06) * smoothstep(0.90, 0.81, x + (n - 0.5) * 0.06), wd = fwidth(y) * 8;
float tr = lerp(smoothstep(0.38, 0.50, abs(frac(y * 8 + abs(x - 0.5) * 2.6) - 0.5) * 2), 0.5, saturate(wd * 1.5));
float rib = smoothstep(0.02, 0.05, abs(abs(x - 0.5) - 0.13));
float3 b = lerp(float3(0.74, 0.79, 0.87), VC * (0.72 + 0.42 * tr) * lerp(0.85, 1, rib), core);
float a = VA * smoothstep(0, 0.07, x) * smoothstep(1, 0.93, x) * (0.75 + 0.6 * n);
float2 px = Parameters.SvPosition.xy + 5.588238 * (View.StateFrameIndexMod8 % 8); Op = step(frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715)))) + 0.01, a);
return b;""", dict(UV=m.e("TextureCoordinate"), Noise=m.tex("Noise", NOISE), VC=vc, VA=(vc, "A")), 3, dict(Op=1))
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_OPACITY_MASK, c, "Op"); m.out(MP.MP_ROUGHNESS, m.sc("Rough", 0.6)); m.out(MP.MP_SPECULAR, m.sc("Spec", 0.3)); m.done()

def smoke():
    m = Mat("M_Smoke", blend=TRANS, shading=UNLIT, usage=[U])
    cd = lambda i, v: m.e("PerInstanceCustomData", data_index=i, const_default_value=v)
    c = m.custom("""
// Soft volumetric-looking puffs: thin at the silhouette, lit from the sun side, fading into whatever they touch.
float3 n = normalize(N), v = normalize(V); float2 uv = WP.xy * 0.0019 + WP.z * float2(0.0015, 0.0021) + R * 5;
float er = Texture2DSample(Noise, NoiseSampler, uv + T * 0.02).r * 0.65 + Texture2DSample(Noise, NoiseSampler, uv * 2.6 - T * 0.03).r * 0.35;
float f = saturate(dot(n, v)); float body = f * f * (3 - 2 * f); body *= body;
float d = length(WP - Cam); float touch = saturate((SD - PD) / 70);
Op = saturate(body * lerp(0.55, 1.35, smoothstep(0.32, 0.68, er)) * 0.42) * pow(1 - Age, 1.5) * smoothstep(0, 0.06, Age) * touch * smoothstep(130, 420, d);
float l = saturate(dot(n, normalize(Sun.xyz)) * 0.45 + 0.55 + (er - 0.5) * 0.5);
return lerp(Shade.rgb, Light.rgb, l) * float3(Tr, Tg, Tb);""", dict(N=m.e("VertexNormalWS"), V=m.e("CameraVectorWS"), WP=m.e("WorldPosition"), Cam=m.e("CameraPositionWS"), PD=m.e("PixelDepth"), SD=m.e("SceneDepth"), T=m.e("Time"), R=m.e("PerInstanceRandom"), Noise=m.tex("Noise", NOISE),
        Age=cd(0, 0), Tr=cd(1, 1), Tg=cd(2, 1), Tb=cd(3, 1), Sun=m.vc("Sun", .3, .3, .8, 1), Light=m.vc("Light", 1, 1, 1, 1), Shade=m.vc("Shade", .5, .5, .7, 1)), 3, dict(Op=1))
    m.out(MP.MP_EMISSIVE_COLOR, c); m.out(MP.MP_OPACITY, c, "Op"); m.done()

def sky():
    m = Mat("M_Sky", shading=UNLIT, two=True, is_sky=True)
    c = m.custom("""
float3 d = normalize(WP - Cam); float el = d.z; float az = atan2(d.y, d.x);
float3 c = lerp(Horizon.rgb, Mid.rgb, smoothstep(-0.02, 0.20, el)); c = lerp(c, Zenith.rgb, smoothstep(0.10, 0.75, el));
float3 sd = normalize(Sun.xyz); float sa = acos(clamp(dot(d, sd), -1, 1));
float3 glow = SunCol.rgb * (exp(-sa * 6.5) * 0.55 + exp(-sa * 1.9) * 0.16) * Halo; c += glow;
if (Stars > 0) {
  float2 g = float2(az * 90, el * 140); float2 id = floor(g); float2 r = frac(sin(float2(dot(id, float2(12.9, 78.2)), dot(id, float2(39.3, 11.1)))) * 43758.5);
  c += smoothstep(0.10, 0.02, length(frac(g) - 0.25 - r * 0.5)) * step(0.88, r.x) * r.y * Stars * smoothstep(0.08, 0.5, el);
}
// Two soft cloud decks on a flat layer, so they converge towards the horizon the way real ones do
float2 pl = d.xy / (max(el, 0) + 0.11);
[unroll] for (int i = 0; i < 2; ++i) {
  float2 uv = pl * (i ? 0.085 : 0.034) + i * 0.37 + T * 0.0004 * (i + 1);
  float q = Texture2DSampleLevel(Noise, NoiseSampler, uv, 0).r * 0.62 + Texture2DSampleLevel(Noise, NoiseSampler, uv * 3.1, 0).r * 0.26 + Texture2DSampleLevel(Noise, NoiseSampler, uv * 9.7, 0).r * 0.12;
  float2 o = normalize(sd.xy + 0.001) * 0.012; float q2 = Texture2DSampleLevel(Noise, NoiseSampler, uv + o, 0).r * 0.62 + Texture2DSampleLevel(Noise, NoiseSampler, (uv + o) * 3.1, 0).r * 0.38;
  float den = smoothstep(1.02 - Cover, 1.30 - Cover, q + (i ? 0.02 : 0.05)); float lit = saturate(0.5 + (q - q2) * 4.5);
  float3 cc = lerp(CloudShade.rgb, CloudCol.rgb, lit * lerp(1, 0.55, den)) + glow * 0.5;
  c = lerp(c, cc, den * (i ? 0.45 : 0.80) * smoothstep(0.0, 0.16, el));
}
float disc = 1 - smoothstep(SunSize * 0.86, SunSize, sa); c = lerp(c, SunCol.rgb * 6, disc);
return c * Bright;""", dict(WP=m.e("WorldPosition"), Cam=m.e("CameraPositionWS"), T=m.e("Time"), Noise=m.tex("Noise", NOISE), Horizon=m.vc("Horizon", 1, .5, .3, 1), Mid=m.vc("Mid", .7, .3, .5, 1), Zenith=m.vc("Zenith", .1, .1, .35, 1),
        Sun=m.vc("Sun", 1, 0, .1, 1), SunCol=m.vc("SunCol", 1, .6, .3, 1), SunSize=m.sc("SunSize", .07), Halo=m.sc("Halo", 1), Stars=m.sc("Stars", 0), Cover=m.sc("Cover", .55), CloudCol=m.vc("CloudCol", 1, .8, .7, 1), CloudShade=m.vc("CloudShade", .5, .3, .5, 1), Bright=m.sc("Bright", 1)))
    m.out(MP.MP_EMISSIVE_COLOR, c); m.done()

def water():
    m = Mat("M_Water")
    c = m.custom("""
float2 p = WP.xy * 0.0004; float3 n = 0; float2 q = p;
[unroll] for (int i = 0; i < 3; ++i) { float s = 1 + i * 1.8; float2 u = p * s + T * float2(0.004, 0.0027) * (i - 0.7); float h = Texture2DSample(Noise, NoiseSampler, u).r; n.x += Texture2DSample(Noise, NoiseSampler, u + float2(0.006, 0)).r - h; n.y += Texture2DSample(Noise, NoiseSampler, u + float2(0, 0.006)).r - h; }
Nm = normalize(float3(n.xy * 1.1, 1)); return Deep.rgb * 0.6;""",
        dict(WP=m.e("WorldPosition"), T=m.e("Time"), Noise=m.tex("Noise", NOISE), Deep=m.vc("Deep", .02, .05, .14, 1)), 3, dict(Nm=3))
    m.m.set_editor_property("tangent_space_normal", False)
    m.out(MP.MP_BASE_COLOR, c); m.out(MP.MP_NORMAL, c, "Nm"); m.out(MP.MP_ROUGHNESS, m.sc("Rough", .10)); m.done()

for f in (surface, rimblur, road, building, foliage, paint, glass, glassclear, mirror, unlit, wolf, track, smoke, sky, water):
    if not only or f.__name__ in only: f()
if not EAL.does_asset_exist("/Game/Maps/Main"):
    w = unreal.EditorLoadingAndSavingUtils.new_blank_map(False); ok = unreal.EditorLoadingAndSavingUtils.save_map(w, "/Game/Maps/Main"); unreal.log(f"DRIFTR map saved {ok}")
unreal.log("DRIFTR assets complete")
