"""Synthesises DRIFTR's original soundtrack into SourceArt/ (two seamless loops)."""
import os, numpy as np
from scipy.signal import butter, sosfilt
from scipy.io import wavfile
SR = 44100; OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "SourceArt"); rng = np.random.default_rng(7)
hz = lambda m: 440 * 2 ** ((m - 69) / 12)
def filt(x, f, t="low", o=2): return sosfilt(butter(o, np.array(f) / (SR / 2), t, output="sos"), x)
def saw(f, n, ph=0): p = (np.arange(n) * f / SR + ph) % 1; return 2 * p - 1
def env(n, a, d, s, r):
    t = np.arange(n) / SR; e = np.minimum(1, t / a) * (s + (1 - s) * np.exp(-t / d)); k = min(n, int(r * SR)); e[n-k:] *= np.linspace(1, 0, k); return e
def add(buf, i, x, g=1.0):
    i = int(i) % len(buf); n = len(x); k = min(n, len(buf) - i); buf[i:i+k] += x[:k] * g
    if k < n: buf[:n-k] += x[k:] * g   # wrap tails so the loop is seamless
def kick(): t = np.arange(int(.32*SR))/SR; return np.sin(2*np.pi*(48*t + 26*(1-np.exp(-t*34))/ .9)) * np.exp(-t*11)
def snare(): t = np.arange(int(.24*SR))/SR; return filt(rng.standard_normal(len(t)), [900,9000], "band")*np.exp(-t*19)*.8 + np.sin(2*np.pi*195*t)*np.exp(-t*28)*.6
def hat(d): t = np.arange(int(.22*SR))/SR; return filt(rng.standard_normal(len(t)), 7500, "high")*np.exp(-t*d)
def ssaw(m, n): return sum(saw(hz(m + d), n, rng.random()) for d in (-.11,-.05,0,.06,.12)) / 5
def echo(x, d, fb, k=4):
    y = x.copy()
    for i in range(1, k+1): y += np.roll(x, int(d*SR)*i) * fb**i
    return y
def finish(L, Rr, name):
    s = np.stack([L, Rr], 1); s = np.tanh(s / np.percentile(np.abs(s), 99.6) * 1.05) * .82
    wavfile.write(f"{OUT}/{name}.wav", SR, (s * 32000).astype(np.int16)); print(name, len(s)/SR, "s")

def night_run():
    bpm = 154; b = 60/bpm*SR; bars = 32; N = int(b*4*bars); dr, ba, pad, ld, ar = (np.zeros(N) for _ in range(5))
    ch = [(53,[65,69,72,76]),(55,[67,71,74,77]),(52,[64,67,71,74]),(57,[69,72,76,79])]*3 + [(50,[62,65,69,72]),(55,[67,71,74,77]),(48,[64,67,72,74]),(52,[64,68,71,74])]
    ch = (ch * 2)[:bars]; K, S, Ho, Hc = kick(), snare(), hat(13), hat(60)
    mel = [[(0,76,1.5),(1.5,77,.5),(2,79,1),(3,81,1)],[(0,79,1.5),(1.5,77,.5),(2,74,2)],[(0,71,1),(1,74,1),(2,79,1.5),(3.5,77,.5)],[(0,76,3),(3,72,.5),(3.5,74,.5)],
           [(0,76,.75),(.75,76,.75),(1.5,77,.5),(2,79,1),(3,84,1)],[(0,83,1.5),(1.5,81,.5),(2,79,1),(3,74,1)],[(0,79,1),(1,77,.5),(1.5,76,.5),(2,74,1),(3,71,1)],[(0,72,2.5),(2.5,71,.5),(3,72,.5),(3.5,74,.5)]]
    for r in range(bars):
        o = r*4*b; root, c = ch[r]; brk = 16 <= r < 20
        for q in range(4):
            if not brk: add(dr, o+q*b, K, 1.0)
            if q % 2 and not brk: add(dr, o+q*b, S, .62)
            add(dr, o+(q+.5)*b, Ho, .34)
            for h in range(4): add(dr, o+(q+h/4)*b, Hc, .13)
        if r % 8 == 7:
            for k in range(8): add(dr, o+(2+k/4)*b, S, .22+.06*k)
        for k in range(8):   # galloping octave bass
            n = int(b*.44); add(ba, o+k*b/2, filt(saw(hz(root-12+(12 if k%2 else 0)), n)+.5*saw(hz(root-12.06), n), 1100)*env(n,.003,.12,.5,.02), .62)
        n = int(b*4); add(pad, o, filt(sum(ssaw(m, n) for m in c), [220,5200], "band")*env(n,.02,1,.8,.06), .19)
        for k in range(16): n = int(b*.24); add(ar, o+k*b/4, filt(saw(hz(c[[0,2,1,3][k%4]]+12), n), 4200)*env(n,.002,.07,.15,.02), .15)
        if r >= 4 and not brk:
            for t, m, d in mel[r % 8]:
                n = int(b*d*.96); vib = np.cumsum(hz(m)*(1+.006*np.sin(2*np.pi*5.8*np.arange(n)/SR)*np.minimum(1,np.arange(n)/SR*4)))/SR
                add(ld, o+t*b, ((2*(vib%1)-1)*.6+np.sign(np.sin(2*np.pi*vib*1.003))*.3)*env(n,.006,.4,.7,.04), .27)
    t = (np.arange(N)/b) % 1; duck = .35+.65*np.minimum(1, t*2.2)
    ld = echo(filt(ld, 6500), b*.75/SR, .33); ar = echo(ar, b*.75/SR, .4); pad *= duck; ba *= duck
    m = dr*.95+ba; finish(m+pad+ld+ar*1.3+np.roll(pad,400)*.4, m+pad+ld+np.roll(ar,int(b/2))*1.1-np.roll(pad,560)*.4, "S_NightRun")

def ink_garage():
    bpm = 92; b = 60/bpm*SR; bars = 16; N = int(b*4*bars); dr, ba, ep, ld = (np.zeros(N) for _ in range(4))
    ch = [(41,[60,64,67,69]),(40,[59,62,67,71]),(45,[60,64,67,71]),(43,[58,62,65,69])]*4; K, S, Hc = kick(), filt(snare(), 5000), hat(45); pen = [72,74,76,79,81,84]
    def tone(m, n): t = np.arange(n)/SR; f = hz(m); return np.sin(2*np.pi*f*t+1.4*np.exp(-t*3)*np.sin(2*np.pi*f*t))+.18*np.sin(2*np.pi*f*4*t)*np.exp(-t*9)
    for r in range(bars):
        o = r*4*b; root, c = ch[r]
        for q in (0, 1.75, 2.5): add(dr, o+q*b, K, .85)
        for q in (1, 3): add(dr, o+q*b, S, .5)
        for k in range(8): add(dr, o+(k/2+(.08 if k%2 else 0))*b, Hc, .2 if k%2 else .12)
        for q, d in ((0,1.4),(2.5,1.2)):
            n = int(b*d)
            for m in c: add(ep, o+q*b, tone(m, n)*env(n,.004,.7,.25,.1), .16)
        for q, m, d in ((0,root,1.4),(1.5,root+12,.4),(2,root+7,.9),(3,root+10,.8)): n = int(b*d); t = np.arange(n)/SR; add(ba, o+q*b, np.tanh(1.6*np.sin(2*np.pi*hz(m)*t))*env(n,.006,.5,.5,.05), .5)
        if r % 4 != 3:
            for q in (0,.5,1.5,2,2.75,3.5):
                if rng.random() < .62: n = int(b*.9); add(ld, o+q*b, tone(int(rng.choice(pen)), n)*env(n,.004,.3,.1,.1), .13)
    ld = echo(ld, b*.75/SR, .45); trem = 1+.22*np.sin(2*np.pi*np.arange(N)*round(4.6*N/SR)/N)
    crk = np.where(rng.random(N) > .9997, rng.random(N), 0); crk = filt(crk, 6000)*.5
    finish(dr+ba+ep*trem+ld+crk, dr+ba+ep*(2-trem)+np.roll(ld,900)+np.roll(crk,7000), "S_InkGarage")
night_run(); ink_garage()
