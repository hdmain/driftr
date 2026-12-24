// The materials of the game (Scripts/make_assets.py) in the browser's shading language, with the lighting they need around them.
import { mats, matVec4s } from './mats.js';

const head = `#version 300 es
precision highp float; precision highp int; precision highp sampler2D; precision highp sampler2DArrayShadow; precision highp samplerCube; precision highp usampler2D;
layout(std140) uniform Frame { vec4 F[64]; };
#define SunDir F[20].xyz
#define SunCol_ (F[21].rgb * F[20].w)
#define Expo exp2(F[21].w)
#define Time F[27].y
#define Snow F[27].z
#define Eye F[28].xyz
#define saturate(x) clamp(x, 0., 1.)
const float PI = 3.14159265;
`;
const vary = (d) => `${d} vec3 vP; ${d} vec3 vN; ${d} vec4 vC; ${d} vec2 vU; ${d} vec2 vU1; ${d} float vW; flat ${d} float vR; flat ${d} vec4 vD;\n`;
const xform = `
layout(location = 0) in vec3 aP; layout(location = 1) in vec4 aN; layout(location = 2) in vec4 aC; layout(location = 3) in vec2 aU; layout(location = 4) in vec2 aU1;
uniform sampler2D uInstT; uniform int uInst; uniform mat4 uVP; uniform vec4 P[${matVec4s}];
vec4 I0, I1, I2, I3, I4;
void inst() { int i = (uInst + gl_InstanceID) * 5; ivec2 t = ivec2(i % 2560, i / 2560); I0 = texelFetch(uInstT, t, 0); I1 = texelFetch(uInstT, t + ivec2(1, 0), 0); I2 = texelFetch(uInstT, t + ivec2(2, 0), 0); I3 = texelFetch(uInstT, t + ivec2(3, 0), 0); I4 = texelFetch(uInstT, t + ivec2(4, 0), 0); }
vec3 place(vec3 p) { vec4 q = vec4(p, 1); return vec3(dot(I0, q), dot(I1, q), dot(I2, q)); }
#ifdef FOLIAGE
vec3 sway(vec3 p) { vec3 w = p + Eye; float s = Time * 1.3 + dot(w.xy, vec2(.0021, .0017)) + I4.x * 6.; return p + vec3(sin(s) + .4 * sin(s * 2.7), cos(s * .8), .4 * sin(s * 1.9)) * 4. * (aC.a > .5 ? 0. : 1.); }
#else
#define sway(p) p
#endif
`;
const vert = xform + vary('out') + `
void main()
{
	inst(); vec3 p = sway(place(aP)); vec3 c0 = vec3(I0.x, I1.x, I2.x), c1 = vec3(I0.y, I1.y, I2.y), c2 = vec3(I0.z, I1.z, I2.z); vec3 n = aN.xyz / max(vec3(dot(c0, c0), dot(c1, c1), dot(c2, c2)), 1e-12); vN = normalize(c0 * n.x + c1 * n.y + c2 * n.z + 1e-9);
#ifdef RAIN
	int k = int(aC.b * 2. + .5); vec3 box = k == 0 ? vec3(1600) : k == 1 ? vec3(4500, 4500, 3000) : vec3(13000, 13000, 6000);
	vec3 q = (fract(vec3(aU, aU1.x) + (k == 0 ? mS0.xyz : k == 1 ? mS1.xyz : mS2.xyz)) - .5) * box; float d = max(length(q), 1.);
	vec3 a = normalize(mVel.xyz), s = cross(a, q / d); s /= max(length(s), .05); float wd = max(.35, d * mPx), ln = clamp(length(mVel.xyz) * mShut, 40., 150.) * (k == 2 ? 1.6 : 1.);
	p = q + s * (aC.r - .5) * wd * 2. + a * (aC.g - .5) * ln;
#endif
	vP = p; vC = aC; vU = aU; vU1 = aU1; vR = I4.x; vD = I3; gl_Position = uVP * vec4(p, 1); vW = gl_Position.w;
}`;
const shadowVert = xform + `void main() { inst(); gl_Position = uVP * vec4(sway(place(aP)), 1); }`;

const light = `
uniform sampler2DArrayShadow uShadow; uniform samplerCube uSky, uIrr; uniform sampler2D uLights; uniform usampler2D uGrid; uniform vec3 uCam; uniform float uDim;
float shadowAt(vec3 p, vec3 n, float z)
{
	int k = z < F[32].x ? 0 : z < F[32].y ? 1 : 2; if (uDim > .5 || z > F[32].z || F[20].w <= 0.) return 1.;
	float tl = F[33][k]; vec3 q = p + n * tl * 1.6 + SunDir * tl * 1.0; vec4 s = mat4(F[4 + k * 4], F[5 + k * 4], F[6 + k * 4], F[7 + k * 4]) * vec4(q, 1); vec3 u = s.xyz * .5 + .5; float r = 0., o = 1.1 / float(textureSize(uShadow, 0).x);
	for (int i = 0; i < 9; ++i) r += texture(uShadow, vec4(u.xy + vec2(float(i % 3) - 1., float(i / 3) - 1.) * o, float(k), u.z)); return mix(r / 9., 1., smoothstep(F[32].z * .85, F[32].z, z));
}
vec3 fresnel(vec3 f0, float voh) { float c = pow(1. - voh, 5.); return saturate(50. * f0.g) * c + (1. - c) * f0; }
vec3 lobe(vec3 f0, float ro, float nol, float nov, float noh, float voh) { float a = max(ro * ro, .0025), a2 = a * a, d = (noh * a2 - noh) * noh + 1.; float D = a2 / (PI * d * d), vis = .5 / (nol * (nov * (1. - a) + a) + nov * (nol * (1. - a) + a) + 1e-5); return min(D * vis, 60.) * fresnel(f0, voh); }
vec2 envAB(float ro, float nov) { vec4 r = ro * vec4(-1, -.0275, -.572, .022) + vec4(1, .0425, 1.04, -.04); float a = min(r.x * r.x, exp2(-9.28 * nov)) * r.x + r.y; return vec2(-1.04, 1.04) * a + r.zw; }
vec3 lit(vec3 base, float ro, float mt, float sp, float coat, vec3 n, vec3 v, float z)
{
	vec3 f0 = mix(vec3(.08 * sp), base, mt), df = base * (1. - mt), o = vec3(0); float nov = saturate(abs(dot(n, v)) + 1e-4); ro = clamp(ro, .03, 1.);
	float nl = dot(n, SunDir); if (nl > 0.) { vec3 h = normalize(v + SunDir); float noh = saturate(dot(n, h)), voh = saturate(dot(v, h)); float sh = shadowAt(vP, normalize(vN) * (dot(vN, SunDir) < 0. ? -1. : 1.), z); vec3 s = df / PI + lobe(f0, ro, nl, nov, noh, voh); if (coat > 0.) { float fc = .04 + .96 * pow(1. - voh, 5.); s = s * (1. - fc) + lobe(vec3(.04), .12, nl, nov, noh, voh); } o += SunCol_ * nl * sh * s; }
	vec2 g = (vP.xy - F[35].xy) * F[35].z; if (all(greaterThan(g, vec2(0))) && all(lessThan(g, vec2(64)))) { uvec4 c = texelFetch(uGrid, ivec2(g), 0);
	for (int i = 0; i < 16; ++i)
	{
		int k = int((c[i >> 2] >> uint((i & 3) * 8)) & 255u); if (k == 255) break; vec4 a = texelFetch(uLights, ivec2(0, k), 0); vec3 d = a.xyz - vP; float d2 = dot(d, d), q = d2 * a.w * a.w; if (q >= 1.) continue; vec3 l = d * inversesqrt(d2); float nol = dot(n, l); if (nol <= 0.) continue;
		vec4 b = texelFetch(uLights, ivec2(1, k), 0), e = texelFetch(uLights, ivec2(2, k), 0); float w = 1. - q * q, at = w * w * 1e4 / (d2 + 100.); if (e.w > -1.5) { float t = saturate((dot(-l, e.xyz) - e.w) * texelFetch(uLights, ivec2(3, k), 0).x); at *= t * t; } if (at <= 0.) continue;
		vec3 h = normalize(v + l); float noh = saturate(dot(n, h)), voh = saturate(dot(v, h)); vec3 s = df / PI + lobe(f0, max(ro, .06), nol, nov, noh, voh) * b.w; if (coat > 0.) { float fc = .04 + .96 * pow(1. - voh, 5.); s = s * (1. - fc) + lobe(vec3(.04), .12, nol, nov, noh, voh) * b.w; } o += b.rgb * at * nol * s;
	} }
	float si = F[25].w; vec3 r = reflect(-v, n); vec2 ab = envAB(ro, nov); vec3 amb = texture(uIrr, n).rgb * df + textureLod(uSky, r, sqrt(ro) * 6.).rgb * (f0 * ab.x + ab.y * saturate(50. * f0.g));
	if (coat > 0.) { float fc = .04 + .96 * pow(1. - nov, 5.); amb = amb * (1. - fc) + textureLod(uSky, r, 1.2).rgb * fc; } return o + amb * si;
}
vec4 fog(vec3 p) // colour, and how much of what is behind still shows
{
	float len = length(p); vec3 d = p / max(len, 1.); float st = F[24].z; if (len <= st) return vec4(0, 0, 0, 1); float fo = F[24].x * .001, h0 = -F[24].y + d.z * st + uCam.z, o = F[22].w * .001 * exp2(-clamp(fo * h0, -60., 60.)), run = len - st, f = max(-127., fo * d.z * run); float sh = abs(f) > .01 ? (1. - exp2(-f)) / f : .6931472; float I = o * sh * run;
	float t = max(saturate(exp2(-I)), 1. - F[24].w); vec3 c = F[22].rgb * (1. - t) + F[23].rgb * pow(saturate(dot(d, SunDir)), F[23].w) * (1. - saturate(exp2(-I))); return vec4(c, t);
}
`;
const skyFn = `
vec3 skyAt(vec3 d)
{
	float el = d.z, az = atan(d.y, d.x); vec3 c = mix(mHorizon.rgb, mMid.rgb, smoothstep(-.02, .20, el)); c = mix(c, mZenith.rgb, smoothstep(.10, .75, el));
	vec3 sd = normalize(mSun.xyz); float sa = acos(clamp(dot(d, sd), -1., 1.)); vec3 glow = mSunCol.rgb * (exp(-sa * 6.5) * .55 + exp(-sa * 1.9) * .16) * mHalo; c += glow;
	if (mStars > 0.) { vec2 g = vec2(az * 90., el * 140.), id = floor(g), r = fract(sin(vec2(dot(id, vec2(12.9, 78.2)), dot(id, vec2(39.3, 11.1)))) * 43758.5); c += (1. - smoothstep(.02, .10, length(fract(g) - .25 - r * .5))) * step(.88, r.x) * r.y * mStars * smoothstep(.08, .5, el); }
	vec2 pl = d.xy / (max(el, 0.) + .11);
	for (int i = 0; i < 2; ++i)
	{
		float I = float(i); vec2 uv = pl * (i == 1 ? .085 : .034) + I * .37 + Time * .0004 * (I + 1.); float q = textureLod(uNoise, uv, 0.).r * .62 + textureLod(uNoise, uv * 3.1, 0.).r * .26 + textureLod(uNoise, uv * 9.7, 0.).r * .12;
		vec2 o = normalize(sd.xy + .001) * .012; float q2 = textureLod(uNoise, uv + o, 0.).r * .62 + textureLod(uNoise, (uv + o) * 3.1, 0.).r * .38; float den = smoothstep(1.02 - mCover, 1.30 - mCover, q + (i == 1 ? .02 : .05)), li = saturate(.5 + (q - q2) * 4.5);
		vec3 cc = mix(mCloudShade.rgb, mCloudCol.rgb, li * mix(1., .55, den)) + glow * .5; c = mix(c, cc, den * (i == 1 ? .45 : .80) * smoothstep(0., .16, el));
	}
	c = mix(c, mSunCol.rgb * 6., 1. - smoothstep(mSunSize * .86, mSunSize, sa)); return c * mBright;
}`;

// Every body fills these in and returns the colour of the surface
const globals = `uniform vec4 P[${matVec4s}]; uniform sampler2D uNoise, uTex, uDepth; uniform vec4 uDepthK; uniform vec2 uPx;
vec3 Em = vec3(0), Nn, VV, WP; float Ro = .8, Mt = 0., Op = 1., Sp = .5;
#define NZ(u) texture(uNoise, u)
#define hash3(id) fract(sin(vec3(dot(id, vec2(12.98, 78.23)), dot(id, vec2(39.3, 11.1)), dot(id, vec2(73.1, 52.7)))) * 43758.5)
float sceneZ() { float d = texture(uDepth, gl_FragCoord.xy * uPx).r; return uDepthK.x > 0. ? uDepthK.x / max(d, 1e-9) : uDepthK.z / (d * 2. - 1. - uDepthK.y); }
float settled(float own, float nz) { return smoothstep(1.02 - own * .55, 1.10 - own * .45, nz) * step(.01, own); }
const vec3 White = vec3(.70, .75, .83);
`;
const paint = `vec3 mat()
{
	float x = vU.x, z = vU.y, y = vU1.x, a = 0.; int k = int(mPattern + .5); float w = max(.004, fwidth(x) + fwidth(z));
	#define EDGE(e, v) smoothstep((e) - w, (e) + w, v)
	if (k == 1) a = 1. - EDGE(.60 + .02 * x, z); else if (k == 2) { float s = abs(abs(y) - .24); a = (1. - EDGE(.13, s)) * EDGE(.62, z); }
	else if (k == 3) { float t = x * .9 + z * 1.1; a = EDGE(.05, t) * (1. - EDGE(.42, t)) + EDGE(.50, t) * (1. - EDGE(.58, t)); }
	else if (k == 4) { vec2 g = vec2(x, z * 1.15 + abs(y) * .6) / .11; g.x += .5 * (fract(floor(g.y) * .5) * 2.); vec2 q = abs(fract(g) - .5); a = step(max(q.x, q.y), .46 * (1. - smoothstep(-1.6, .9, x))); }
	else if (k == 5) a = EDGE(-.15 + z * .45, -x); else if (k == 6) { float t = z - .50 - .16 * sin(x * 1.25 + .4); a = 1. - EDGE(0., abs(t) - .07); a = max(a, 1. - EDGE(.012, abs(t + .115))); }
	else if (k == 7) a = EDGE(.5, fract((x - z * .6) * 1.6)) * (1. - EDGE(.66, z)) * EDGE(.30, z) * (1. - EDGE(.2, x));
	vec3 b = mix(mC1.rgb, mC2.rgb, saturate(a)); float fr = pow(1. - saturate(dot(Nn, VV)), 2.); b = mix(b, mix(b, mPearl.rgb, .75), fr * mPearlAmt); b *= mix(1., .72, fr * saturate(mMetal * 1.4));
	Ro = mRough; float sn = settled(mOwn, normalize(vN).z + (NZ(vec2(x, y) * .45).r - .5) * .22); b = mix(b, White, sn); Ro = mix(Ro, .85, sn); Mt = mMetal * (1. - sn); return b;
}`;
const body = {
	Surface: `vec3 mat()
{
	vec3 p = WP * .0011, an = abs(Nn); vec2 uv = an.z > .6 ? p.xy : an.x > an.y ? p.yz : p.xz; vec4 n = NZ(uv), n2 = NZ(uv * .17), n3 = NZ(uv * 5.3); float v = (n2.r - .5) * .9 + (n.r - .5) * .45 + (n3.b - .5) * .35;
	vec3 b = vC.rgb * mTint.rgb * (1. + v * mGrain * .75); b *= 1. + (vR - .5) * mRandomTint; b = mix(b, b * vec3(.94, .97, 1.06), saturate(n2.a) * mGrain * .5); Em = vC.rgb * vC.a * mEmis; Ro = saturate(mRough + (n.r - .5) * .25 * mGrain);
	float sn = mOwn < -.5 ? Snow * smoothstep(.50, .80, Nn.z + (n.r - .5) * .35) : settled(mOwn, Nn.z); b = mix(b, White * (.90 + .2 * n3.b), sn); Em *= 1. - sn; Ro = mix(Ro, .8, sn); Mt = mMetal * (1. - sn); Sp = mSpec; return saturate(b);
}`,
	Paint: paint, PaintMatte: paint,
	RimBlur: `vec3 mat() { Op = mFade; Ro = mRough; Mt = mMetal; return saturate(vC.rgb * mTint.rgb); }`,
	Road: `
#define BAND(x, w, f) saturate((min((x) + (f) * .5, (w)) - max((x) - (f) * .5, -(w))) / (f))
#define RUN(t, d) (floor(t) * (d) + min(fract(t), (d)))
#define DASH(t, d, f) ((RUN((t) + (f) * .5, d) - RUN((t) - (f) * .5, d)) / (f))
vec3 mat()
{
	vec2 Q = WP.xy * .01, q = vU; vec4 n = NZ(Q * .11), n2 = NZ(Q * .013), n3 = NZ(Q * .6); float wear = smoothstep(.26, .46, n3.r * .6 + n.b * .4); vec4 ag = NZ(Q * 2.9); Sp = mSpec;
	vec3 b = mix(vec3(.040, .041, .043), vec3(.066, .066, .067), smoothstep(.30, .70, n2.r * .5 + n.r * .5)) * (.70 + .35 * n3.b + .30 * ag.b); float ln = 0.; vec3 lc = vec3(.82, .82, .80); vec2 fq = max(vec2(.015), fwidth(q)), fw = max(vec2(.015), fwidth(Q));
	if (mMode < .5) { float r = abs(abs(q.x) - 1.9); b *= mix(.80, 1., smoothstep(.1, .8, r)); ln = BAND(abs(q.x) - (mHalf - .35), .075, fq.x); float ce = BAND(q.x, .075, fq.x); if (ce > ln) { lc = vec3(.85, .50, .08); ln = ce; } }
	else if (mMode > 2.5)
	{
		ln = max(BAND(abs(q.x) - (mHalf - .40), .06, fq.x), BAND(q.x, .06, fq.x) * DASH(q.y / 6., .34, fq.y / 6.)); vec2 pc = floor(vec2(q.x / 2.4 + 9., q.y / 5.5)), pf = fract(vec2(q.x / 2.4 + 9., q.y / 5.5)); vec3 ph = hash3(pc);
		vec2 pe = abs(pf - .5) * 2.; float pt = step(.78, ph.x) * step(pe.x, .55 + .4 * ph.y) * step(pe.y, .35 + .6 * ph.z); b *= mix(1., .62, pt); ln *= 1. - pt * .8;
		float ho = step(.93, ph.y) * (1. - smoothstep(.45, .62, length((pf - .5) * vec2(2.4, 5.5)) + (n3.r - .5) * .5)); b = mix(b, vec3(.030, .026, .022), ho); ln *= 1. - ho; float cr = (1. - smoothstep(0., .030, abs(n.g - .5))) * smoothstep(.45, .6, n2.b); b *= 1. - .5 * cr;
	}
	else if (mMode < 1.5)
	{
		vec2 g = fract((Q + mPitch * .5) / mPitch) * mPitch - mPitch * .5, a = abs(g); bool sx = a.y < mHalf, sy = a.x < mHalf;
		if (!(sx && sy)) { vec2 k = sx ? g : g.yx; float al = abs(k.x) - mHalf; vec2 fk = sx ? fw : fw.yx; ln = max(BAND(abs(k.y) - (mHalf - .4), .08, fk.y), BAND(k.y, .08, fk.y) * step(6., al) * DASH(k.x / 8., .6, fk.x / 8.)); ln = max(ln, al > .9 && al < 4.2 ? DASH(k.y / .9, .5, fk.y / .9) * step(abs(k.y), mHalf - .6) : 0.); ln = max(ln, BAND(al - 5.2, .2, fk.x) * step(0., k.y * sign(k.x)) * step(abs(k.y), mHalf - .4)); }
	}
	else { vec2 g = Q - mLot.xy; float row = abs(abs(g.y) - mLot.a); if (abs(g.x) < mLot.z) { ln = DASH((g.x + .06) / 2.8, .12 / 2.8, fw.x / 2.8) * BAND(row, 5.2, fw.y); ln = max(ln, BAND(row, .06, fw.y)); } }
	ln *= mix(.35, 1., wear) * .92; b = mix(b, lc, ln); float pud = mWet * smoothstep(.50 - .10 * mWet, .68 - .08 * mWet, n2.r * .62 + n.r * .38); b *= mix(1., .55, mWet) * mix(1., .6, pud); Ro = mix(mix(.78 + .15 * (ag.b - .5), .40 + .2 * (ag.b - .5), mWet), .05, pud);
	if (Snow > .01) { float rut = 0.; if (mMode < .5 || mMode > 2.5) rut = 1. - smoothstep(.12, .50, abs(abs(fract(q.x / 3.7) - .5) * 3.7 - .8) + (n3.r - .5) * .35); float bare = saturate(rut * (.20 + 1.1 * n.r) + smoothstep(.62, .80, n2.r * .6 + n.r * .4) * .35); b = mix(b, mix(vec3(.62, .67, .76), b * 1.5 + .10, bare * .75) * (.92 + .16 * n3.b), Snow); Ro = mix(Ro, .72 - .25 * bare, Snow); }
	return b;
}`,
	Building: `vec3 mat()
{
	vec3 Q = WP * .01, an = abs(Nn); float R = vR, R2 = fract(R * 7.31); vec3 wall = mix(mColA.rgb, mColB.rgb, fract(R * 3.7)) * (.75 + .5 * R2); vec4 n = NZ(Q.xy * .03 + Q.z * .021); if (an.z > .7) return mix(wall * .5 * (.8 + .4 * n.r), White, Snow);
	float u = an.x > an.y ? Q.y : Q.x, fw = mix(1.5, 3.4, fract(R * 5.3)), fh = 3.3; vec2 c = vec2(u / fw, Q.z / fh), id = floor(c), f = fract(c); vec3 h = fract(sin(vec3(dot(id, vec2(12.98, 78.23)) + R * 91., dot(id, vec2(39.34, 11.13)) + R * 37., dot(id, vec2(73.1, 52.7)) + R * 53.)) * 43758.5);
	float ribbon = step(.72, R2); vec2 lo = mix(vec2(.16, .24), vec2(.02, .32), ribbon), hi = 1. - vec2(lo.x, .16); vec2 px = max(fwidth(c), 1e-4), in2 = saturate((f - lo) / px + .5) * saturate((hi - f) / px + .5); float win = in2.x * in2.y * step(1., id.y); float far = saturate(max(px.x, px.y) * 1.2 - .6); // far off, windows melt into an even glow
	float mean = (hi.x - lo.x) * (hi.y - lo.y); win = mix(win, mean * step(1., id.y), far); wall *= mix(1., .72, step(f.y, .07) * (1. - far)) * (.85 + .3 * n.r); float on = mix(step(1. - mLit, h.x), mLit, far); vec3 w = mix(h.y < .68 ? vec3(1, .72, .42) : vec3(.78, .90, 1), vec3(.93, .78, .60), far);
	float cur = mix(1., .55, step(h.z, f.x) * step(.5, h.y) * (1. - far)), shade = .65 + .35 * smoothstep(.1, .9, f.y); Em = w * on * cur * shade * mEmis * mix(.35 + .65 * h.z, .675, far) * win * mix(1., .6, far); Ro = mix(.8, .12, win * (1. - far)); float gl = .35 + .3 * f.y; return mix(wall, mix(mGlass.rgb * .5, mGlass.rgb, gl * .8 + .2), win);
}`,
	Foliage: `vec3 mat()
{
	vec3 p = WP * .0052; vec2 uv = p.xy + p.z * vec2(.71, .53) + vR * 7.; vec4 n = NZ(uv), n2 = NZ(uv * .31), n3 = NZ(uv * 2.7); vec3 N = normalize(vN); float f = abs(dot(N, VV)); Op = vC.a > .5 ? 1. : saturate(f * 1.35 + (n.g - .45) * .9 + (n3.r - .5) * .9); Op = saturate((Op - .3333) / max(fwidth(Op), .02) + .5);
	float up = saturate(N.z * .5 + .5 + (n.r - .5) * .7 + (n3.r - .5) * .7); vec3 b = vC.rgb * mix(.42, 1.18, smoothstep(.15, .95, up)); b = mix(b, b * vec3(1.18, 1.08, .72), smoothstep(.5, .75, n2.r) * .6); b *= 1. + (vR - .5) * .4; Ro = mRough; Sp = mSpec; return mix(b, White, Snow * smoothstep(.52, .78, up));
}`,
	Glass: `vec3 mat() { float f = pow(1. - saturate(dot(Nn, VV)), 4.); Em = mSky.rgb * f * .10; Ro = mRough; Sp = mSpec; return vec3(.012, .014, .017); }`,
	GlassClear: `vec3 mat() { float f = pow(1. - saturate(dot(Nn, VV)), 3.); Em = mSky.rgb * f * .16; Op = mix(.46, .93, f); float sn = smoothstep(1.05 - mOwn * .42, 1.14 - mOwn * .36, Nn.z) * step(.01, mOwn); Op = mix(Op, .97, sn); Em *= 1. - sn; Ro = mix(mRough, .85, sn); Sp = mSpec; return mix(vec3(.010, .012, .014), White, sn); }`,
	Mirror: `vec3 mat() { return max(vec3(0), texture(uTex, vec2(vU.x, 1. - vU.y)).rgb) * mGain * vec3(.88, .92, .95) / Expo; }`,
	Unlit: `vec3 mat() { return vC.rgb * mTint.rgb * mGlow * (1. - mFlicker * step(.93, fract(sin(floor(Time * 14.) + vR * 77.) * 437.5))); }`,
	Sign: `vec3 mat() { vec3 t = texture(uTex, vU).rgb; float k = mFlick * step(.965, fract(sin(floor(Time * 11.) + floor(WP.x * .002) * 3.1 + floor(WP.y * .002) * 7.7) * 437.5)); return t * mGlow * (1. - .7 * k); }`,
	Glow: `vec3 mat() { return vC.rgb * vC.a * vC.a * mGlow * mTint.rgb; }`,
	Petal: `vec3 mat() { Op = mAlpha; return mTint.rgb; }`,
	Rain: `vec3 mat() { int k = int(vC.b * 2. + .5); float box = k == 0 ? 1600. : k == 1 ? 3000. : 6000., d = length(vP), r = d / box, f = smoothstep(120., 260., d) * (1. - smoothstep(k == 2 ? .55 : .40, k == 2 ? 1.05 : .60, r)) * (k == 0 ? 1. : smoothstep(.10, .22, r)); f *= saturate((sceneZ() - vW) * .1); Op = saturate(f * (1. - abs(2. * vC.r - 1.)) * sin(3.14159 * saturate(vC.g)) * mAlpha * (k == 0 ? 1. : k == 1 ? .8 : .55)); return mTint.rgb; }`,
	Skid: `vec3 mat() { float n = NZ(vec2(vU.x * .7, vU.y * .05)).b, e = smoothstep(0., .12, vU.x) * (1. - smoothstep(.88, 1., vU.x)); Op = saturate(vC.a * e * (.55 + .75 * n)); return vC.rgb; }`,
	Track: `vec3 mat()
{
	float x = vU.x, y = vU.y, n = NZ(vec2(x * .3, y * .21)).r, core = smoothstep(.10, .19, x + (n - .5) * .06) * (1. - smoothstep(.81, .90, x + (n - .5) * .06)), wd = fwidth(y) * 8.; float tr = mix(smoothstep(.38, .50, abs(fract(y * 8. + abs(x - .5) * 2.6) - .5) * 2.), .5, saturate(wd * 1.5)), rib = smoothstep(.02, .05, abs(abs(x - .5) - .13));
	Op = saturate(vC.a * smoothstep(0., .07, x) * (1. - smoothstep(.93, 1., x)) * (.75 + .6 * n)); Ro = mRough; Sp = mSpec; return mix(vec3(.74, .79, .87), vC.rgb * (.72 + .42 * tr) * mix(.85, 1., rib), core);
}`,
	Smoke: `vec3 mat()
{
	vec2 uv = WP.xy * .0019 + WP.z * vec2(.0015, .0021) + vR * 5.; float er = NZ(uv + Time * .02).r * .65 + NZ(uv * 2.6 - Time * .03).r * .35, f = saturate(dot(normalize(vN), VV)), bd = f * f * (3. - 2. * f); bd *= bd; float d = length(vP), touch_ = saturate((sceneZ() - vW) / 70.), Age = vD.x;
	Op = saturate(bd * mix(.55, 1.35, smoothstep(.32, .68, er)) * .42) * pow(saturate(1. - Age), 1.5) * smoothstep(0., .06, Age) * touch_ * smoothstep(130., 420., d); float l = saturate(dot(normalize(vN), normalize(mSun.xyz)) * .45 + .55 + (er - .5) * .5); return mix(mShade.rgb, mLight.rgb, l) * vD.yzw;
}`,
	Sky: skyFn + `vec3 mat() { return skyAt(normalize(vP - uCam)); }`,
	Water: `vec3 mat()
{
	vec2 p = WP.xy * .0004; vec2 n = vec2(0); for (int i = 0; i < 3; ++i) { float I = float(i), s = 1. + I * 1.8; vec2 u = p * s + Time * vec2(.004, .0027) * (I - .7); float h = NZ(u).r; n.x += NZ(u + vec2(.006, 0)).r - h; n.y += NZ(u + vec2(0, .006)).r - h; } Nn = normalize(vec3(n * 1.1, 1)); Ro = mRough; return mDeep.rgb * .6;
}`,
	Wolf: `vec3 mat()
{
	vec4 t = texture(uTex, vU); Op = t.a; Op = saturate((Op - .3333) / max(fwidth(Op), .02) + .5); vec3 v = VV, N = normalize(vN); float d = length(vP) * .01; vec2 g = vU * mPrisms; g.x += .5 * fract(floor(g.y) * .5) * 2.; vec2 id = floor(g), f = abs(fract(g) - .5); vec3 h = hash3(id) - .5; float near = saturate(1.6 - d * .10), back = pow(saturate(dot(N, v)), .6), gl = pow(saturate(dot(normalize(N + h * .9), v)), 60.);
	float cell = mix(1., .80 + .35 * step(max(f.x, f.y), .42), near); Em = t.rgb * mGlow * cell * (back * saturate(1.25 - d * .011) + gl * 2.5 * near); Ro = mRough; Sp = mSpec; return t.rgb * cell;
}`,
};
const unlit = new Set(['Mirror', 'Unlit', 'Sign', 'Glow', 'Petal', 'Rain', 'Skid', 'Smoke', 'Sky']); export const masked = new Set(['RimBlur', 'Foliage', 'Track', 'Wolf']); const texd = { Mirror: 1, Sign: 1, Wolf: 1 };
export function materialSource(i, msaa)
{
	const m = mats[i], n = m.name, defs = m.defs + (n === 'Foliage' ? '#define FOLIAGE\n' : '') + (n === 'Rain' ? '#define RAIN\n' : ''), trans = m.kind === 1, clear = n === 'GlassClear';
	const end = n === 'Sky' ? 'o = vec4(min(c * Expo, vec3(40)), 1);' : n === 'Glow' ? 'float z_ = sceneZ(); if (vW > z_ + z_ * z_ * 2e-7 + .8) discard; o = vec4(min(c * fog(vP - uCam).a * Expo, vec3(40)), 0);' : `vec4 f = fog(vP - uCam); c = min((c * f.a + f.rgb) * Expo, vec3(40)); o = vec4(${trans ? 'c * Op, Op' : 'c, ' + (masked.has(n) ? 'Op' : '1')});`;
	const frag = head + defs + vary('in') + globals + light + body[n] + `
out vec4 o;
void main()
{
	${trans && n !== 'Glow' && n !== 'Rain' && n !== 'Smoke' ? `float z_ = sceneZ(); if (vW > z_ + z_ * z_ * 2e-7 + ${n === 'Skid' ? '4.' : '.8'}) discard;` : ''}
	VV = normalize(uCam - vP); WP = vP + Eye; Nn = normalize(vN); ${m.two || clear ? 'if (dot(Nn, VV) < 0.) Nn = -Nn;' : ''} vec3 c = mat(); ${masked.has(n) && !msaa ? 'if (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715)))) >= Op) discard;' : masked.has(n) ? 'if (Op < .02) discard;' : ''}
	${unlit.has(n) ? '' : `c = lit(c, Ro, Mt, Sp, ${n === 'Paint' ? '1.' : '0.'}, Nn, VV, dot(vP, F[29].xyz)) + Em;`}
	${end}
}`;
	return { vs: head + defs + vert, fs: frag, shadow: head + defs + shadowVert, textured: !!texd[n], masked: masked.has(n) };
}
export const depthFrag = `#version 300 es
precision mediump float; void main() {}`;
export const quadVert = `#version 300 es
out vec2 u; void main() { u = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.; gl_Position = vec4(u * 2. - 1., 0, 1); }`;
const skyMat = mats.findIndex(m => m.name === 'Sky');
export const cubeFrag = head + mats[skyMat].defs + `uniform vec4 P[${matVec4s}]; uniform sampler2D uNoise; uniform int uFace; in vec2 u; out vec4 o;` + skyFn + `
void main() { vec2 s = u * 2. - 1.; vec3 d = uFace == 0 ? vec3(1, -s.y, -s.x) : uFace == 1 ? vec3(-1, -s.y, s.x) : uFace == 2 ? vec3(s.x, 1, s.y) : uFace == 3 ? vec3(s.x, -1, -s.y) : uFace == 4 ? vec3(s.x, -s.y, 1) : vec3(-s.x, -s.y, -1); d = normalize(d); vec3 g = F[25].rgb; o = vec4(min(mix(g, skyAt(d), smoothstep(-.01, .01, d.z)), vec3(30)), 1); }`;
export const irrFrag = head + `uniform samplerCube uSky; uniform int uFace; in vec2 u; out vec4 o;
void main() { vec2 s = u * 2. - 1.; vec3 d = uFace == 0 ? vec3(1, -s.y, -s.x) : uFace == 1 ? vec3(-1, -s.y, s.x) : uFace == 2 ? vec3(s.x, 1, s.y) : uFace == 3 ? vec3(s.x, -1, -s.y) : uFace == 4 ? vec3(s.x, -s.y, 1) : vec3(-s.x, -s.y, -1); d = normalize(d); vec3 t = normalize(cross(abs(d.z) < .9 ? vec3(0, 0, 1) : vec3(1, 0, 0), d)), b = cross(d, t), c = vec3(0);
	for (int i = 0; i < 200; ++i) { float a = (float(i) + .5) / 200., r = sqrt(a), p = float(i) * 2.399963; c += textureLod(uSky, t * r * cos(p) + b * r * sin(p) + d * sqrt(1. - a), 3.).rgb; } o = vec4(c / 200., 1); }`;
export const downFrag = `#version 300 es
precision highp float; uniform sampler2D uTex; uniform vec2 uPx; uniform float uThr; in vec2 u; out vec4 o; vec3 g(vec2 q) { vec3 c = texture(uTex, u + q * uPx).rgb; if (uThr >= 0.) { float l = dot(c, vec3(.3, .59, .11)); c *= clamp((l - uThr) * .5, 0., 1.); c /= 1. + l * .04; } return c; }
void main() { o = vec4((g(vec2(0)) * 4. + g(vec2(-1, -1)) + g(vec2(1, -1)) + g(vec2(-1, 1)) + g(vec2(1, 1))) / 8., 1); }`;
export const upFrag = `#version 300 es
precision highp float; uniform sampler2D uTex; uniform vec2 uPx; uniform float uK; in vec2 u; out vec4 o; vec3 g(float x, float y) { return texture(uTex, u + vec2(x, y) * uPx).rgb; }
void main() { o = vec4((g(-2., 0.) + g(2., 0.) + g(0., 2.) + g(0., -2.) + 2. * (g(-1., 1.) + g(1., 1.) + g(1., -1.) + g(-1., -1.))) / 12. * uK, 1); }`;
export const aoFrag = head + `uniform sampler2D uDepth; uniform vec4 uDepthK; uniform vec2 uPx; in vec2 u; out vec4 o;
float zAt(ivec2 q) { float d = texelFetch(uDepth, q, 0).r; return uDepthK.x > 0. ? uDepthK.x / max(d, 1e-9) : uDepthK.z / (d * 2. - 1. - uDepthK.y); } vec3 at(ivec2 i) { i = clamp(i, ivec2(0), textureSize(uDepth, 0) - 1); float z = zAt(i); vec2 q = (vec2(i) + .5) * uPx; return vec3((q * 2. - 1.) * vec2(F[29].w, F[30].w) * z, z); }
void main() { ivec2 c = ivec2(gl_FragCoord.xy) * 2; vec3 p = at(c); if (p.z > 9000.) { o = vec4(1); return; } vec3 l = p - at(c - ivec2(1, 0)), r = at(c + ivec2(1, 0)) - p, d = p - at(c - ivec2(0, 1)), t = at(c + ivec2(0, 1)) - p; vec3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(d.z) < abs(t.z) ? d : t)); if (n.z > 0.) n = -n;
	float R = min(110., p.z * .3), a = 0., ph = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715)))) * 6.283; vec2 sc = min(R / p.z / vec2(F[29].w, F[30].w) * .5, vec2(.12)); for (int i = 0; i < 10; ++i) { float k = (float(i) + .6) / 10., g = float(i) * 2.4 + ph; vec3 q = at(ivec2((u + vec2(cos(g), sin(g)) * k * sc) / uPx)) - p; float L = dot(q, q); a += max(0., dot(q, n) - .012 * p.z * .1 - 2.) / (L * .02 + 12.) * max(0., 1. - L / (R * R)); } o = vec4(vec3(1. - .55 * min(1., a * .5) * smoothstep(9000., 5000., p.z)), 1); }`;
export const aoBlur = `#version 300 es
precision highp float; uniform sampler2D uTex; uniform vec2 uPx; in vec2 u; out vec4 o; void main() { float a = 0.; for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) a += texture(uTex, u + (vec2(x, y) - 1.5) * uPx).r; o = vec4(vec3(a / 16.), 1); }`;
export const finalFrag = head + `uniform sampler2D uTex, uBloom; uniform vec2 uPx; uniform float uFade; in vec2 u; out vec4 o;
vec3 film(vec3 c) { const float Sl = .88, To = .55, Sh = .26, Wc = .04, Ts = 1. - To, Ss = 1. + Wc - Sh; const float L10 = .4342945; float bt = .18 / Ts - 1., tm = log(.18) * L10 - .5 * log((1. + bt) / (1. - bt)) * (Ts / Sl), st = (1. - To) / Sl - tm, sm = Sh / Sl - st; vec3 l = log(max(c, 1e-5)) * L10, s = Sl * (l + st); vec3 a = 2. * Ts / (1. + exp(-2. * Sl / Ts * (l - tm))), b = 1. + Wc - 2. * Ss / (1. + exp(2. * Sl / Ss * (l - sm))); a = mix(s, a, vec3(lessThan(l, vec3(tm)))); b = mix(s, b, vec3(greaterThan(l, vec3(sm)))); vec3 t = clamp((l - tm) / (sm - tm), 0., 1.); if (sm < tm) t = 1. - t; t = (3. - 2. * t) * t * t; return mix(a, b, t); }
void main()
{
	vec3 c = texture(uTex, u).rgb; { vec3 b = (texture(uTex, u + vec2(uPx.x, 0)).rgb + texture(uTex, u - vec2(uPx.x, 0)).rgb + texture(uTex, u + vec2(0, uPx.y)).rgb + texture(uTex, u - vec2(0, uPx.y)).rgb) * .25; vec3 q = c / (1. + c), w = b / (1. + b); q = clamp(q + (q - w) * .22, vec3(0), vec3(.97)); c = q / (1. - q); } c += texture(uBloom, u).rgb * F[26].x * .30;
	vec2 q = (u - .5) * vec2(F[29].w / F[30].w, 1) * 2. * .5; float vg = 1. / (1. + dot(q, q) * F[26].z * F[26].z * 4.); c *= vg * vg;
	const mat3 A = mat3(.613097, .070194, .020616, .339523, .916354, .109570, .047379, .013452, .869815), B = mat3(1.704859, -.130078, -.023964, -.621715, 1.140735, -.128976, -.083299, -.010560, 1.153013); const vec3 Y = vec3(.2722287, .6740818, .0536895);
	c = A * max(c, 0.); c = max(vec3(0), mix(vec3(dot(c, Y)), c, F[26].w)); c = pow(c / .18, vec3(F[27].x)) * .18; c = mix(vec3(dot(c, Y)), c, .96); c = film(c); c = mix(vec3(dot(c, Y)), c, .93); c = clamp(B * max(c, 0.), 0., 1.); c = mix(c * 12.92, 1.055 * pow(c, vec3(1. / 2.4)) - .055, step(vec3(.0031308), c));
	o = vec4(c + (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715)))) - .5) / 255., 1);
}`;
export const uiVert = `#version 300 es
layout(location = 0) in vec2 a; layout(location = 1) in vec2 b; layout(location = 2) in vec4 c; uniform vec2 uSize; out vec2 u; out vec4 k; void main() { u = b; k = c; gl_Position = vec4(a.x / uSize.x * 2. - 1., 1. - a.y / uSize.y * 2., 0, 1); }`;
export const uiFrag = `#version 300 es
precision highp float; uniform sampler2D uTex; uniform float uPic; in vec2 u; in vec4 k; out vec4 o; void main() { vec4 t = texture(uTex, u); o = uPic > .5 ? vec4(k.rgb * t.rgb, k.a) : vec4(k.rgb, k.a * t.a); }`;
