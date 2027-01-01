#!/usr/bin/env python3
"""Seamless PBR sets: *_BC (sRGB), *_N (DirectX normal, green down), *_ORM (occlusion, roughness, height)."""
import pathlib, sys, numpy as np
from scipy.ndimage import gaussian_filter, distance_transform_edt
from PIL import Image
from concurrent.futures import ThreadPoolExecutor
OUT = pathlib.Path(__file__).resolve().parents[2] / "SourceArt/Textures"; OUT.mkdir(parents=True, exist_ok=True); N = 1024
def noise(seed, lo, hi, n=N, slope=1.0):
    """Tileable band-limited noise, normalised to 0-1."""
    r = np.random.default_rng(seed); f = np.fft.fftfreq(n) * n; k = np.hypot(*np.meshgrid(f, f)); a = np.where((k >= lo) & (k <= hi), 1 / np.maximum(k, 1) ** slope, 0); x = np.fft.ifft2(a * np.exp(2j * np.pi * r.random((n, n)))).real; x -= x.mean(); return np.clip(.5 + x / (5 * x.std()), 0, 1)
def cells(seed, count, n=N):
    """Tileable Voronoi: distance to nearest and second-nearest point (pixels), and the id."""
    from scipy.spatial import cKDTree
    r = np.random.default_rng(seed); g = int(np.sqrt(count)); p = (np.stack(np.meshgrid(np.arange(g), np.arange(g)), -1).reshape(-1, 2) + r.uniform(.05, .95, (g * g, 2))) * n / g; off = np.array([(i, j) for i in (-1, 0, 1) for j in (-1, 0, 1)]) * n; q = np.vstack([p + o for o in off]); d, i = cKDTree(q).query(np.stack(np.meshgrid(np.arange(n), np.arange(n), indexing="ij"), -1).reshape(-1, 2), 2, workers=2); return d[:, 0].reshape(n, n), d[:, 1].reshape(n, n), (i[:, 0] % (g * g)).reshape(n, n)
def mix(a, b, t): t = t[..., None]; return np.asarray(a) * (1 - t) + np.asarray(b) * t
def sstep(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def save(name, col, h, rough, strength, metal=None):
    w = lambda a, s: Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT / f"T_{name}_{s}.png")
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength; gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength; n = np.stack([-gx, -gy, np.ones_like(h)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True); blur = gaussian_filter(h, 9, mode="wrap"); ao = np.clip(1 - np.maximum(blur - h, 0) * 2.2, .3, 1)
    w(col, "BC"); w(n * .5 + .5, "N"); w(np.stack([ao, np.clip(rough, .03, 1), h], -1), "ORM")
def asphalt():
    d, e, i = cells(1, 26000); r = np.random.default_rng(2).random(26000 + 999); st = np.clip(1 - d / 4.2, 0, 1) ** .6; big = noise(3, 1, 6); mid = noise(4, 8, 60); fine = noise(5, 80, 400, slope=.3); h = np.clip(.22 + .5 * st * (.6 + .4 * r[i]) + .12 * mid + .16 * fine, 0, 1)
    d2, e2, _ = cells(7, 30); crack = np.clip(1 - (e2 - d2 + (noise(8, 6, 40) - .5) * 26) / 2.0, 0, 1) * sstep(.58, .70, noise(9, 1, 5)); h = h * (1 - .8 * crack); v = .055 + .055 * r[i] * st + .035 * (big - .5) + .03 * (mid - .5); c = np.stack([v, v * 1.0, v * 1.03], -1) * 1.9; c *= (1 - .6 * crack)[..., None]; save("Asphalt", c ** (1 / 1.35), h, .80 + .12 * fine - .10 * st, 3.2)
def gravel():
    d, e, i = cells(11, 3600); r = np.random.default_rng(12).random((3601, 3)); edge = np.clip((e - d) / 9, 0, 1); lump = np.sqrt(np.clip(1 - (d / 13) ** 2, 0, 1)); h = np.clip(lump * (.45 + .55 * r[i, 0]) * edge ** .4 + .1 * noise(13, 60, 300, slope=.3), 0, 1); c = mix((.30, .25, .20), (.62, .57, .50), r[i, 1]) * (.45 + .6 * h)[..., None] * (.85 + .3 * noise(14, 1, 8))[..., None]; save("Gravel", c, h, .92 - .1 * h, 5)
def grass():
    b = np.zeros((N, N)); r = np.random.default_rng(21); yy = np.linspace(0, 1, 26)
    for _ in range(26000): x, y, a, L, z = r.uniform(0, N), r.uniform(0, N), r.uniform(0, 2 * np.pi), r.uniform(14, 34), r.uniform(.25, 1); px = (x + np.cos(a) * yy * L + np.sin(a) * yy ** 2 * 5).astype(int) % N; py = (y + np.sin(a) * yy * L).astype(int) % N; b[py, px] = np.maximum(b[py, px], z * (.45 + .55 * yy))
    b = gaussian_filter(b, .7, mode="wrap"); dry = sstep(.45, .8, noise(22, 2, 14)); c = mix(mix((.09, .15, .04), (.33, .46, .15), b), mix((.20, .17, .08), (.60, .53, .27), b), dry * .55); save("Grass", c, b, .88 - .15 * b, 4)
def rock():
    a = noise(31, 2, 60, slope=1.35); rid = 1 - np.abs(noise(32, 2, 40, slope=1.2) * 2 - 1); d, e, i = cells(33, 90); fac = np.clip((e - d) / 30, 0, 1) ** .5; h = np.clip(.45 * a + .3 * rid + .25 * fac, 0, 1); h = (h - h.min()) / np.ptp(h); c = mix((.20, .185, .17), (.55, .52, .48), h) * (.8 + .4 * noise(34, 1, 5))[..., None]; c = mix(c, (.22, .25, .12), sstep(.62, .85, noise(35, 3, 30)) * .5); save("Rock", c, h, .86 - .12 * h, 9)
def sand():
    y = np.linspace(0, 2 * np.pi, N, endpoint=False)[:, None]; w = np.sin(y * 18 + (noise(41, 1, 6) - .5) * 14) * .5 + .5; g = noise(42, 100, 500, slope=.1); h = .55 * w * (.4 + noise(43, 1, 5)) + .25 * g; c = mix((.55, .45, .31), (.82, .73, .56), np.clip(h * 1.1, 0, 1)); save("Sand", c, h, .93 - .1 * g, 3)
def tiles(n, bond, gap, seed):
    y, x = np.mgrid[0:N, 0:N]; row = y * n[0] // N; xs = (x + (row % 2) * bond * N / n[1]) % N; col = (xs * n[1] // N).astype(int); u = xs % (N / n[1]); v = y % (N / n[0]); e = np.minimum(np.minimum(u, N / n[1] - u), np.minimum(v, N / n[0] - v)); return e, np.random.default_rng(seed).random((n[0], n[1], 3))[row, col]
def pavement():
    e, r = tiles((8, 8), .5, 3, 51); t = sstep(1.5, 5, e); f = noise(52, 40, 400, slope=.4); big = noise(53, 2, 20); h = t * (.7 + .12 * r[..., 0]) + .10 * f; c = mix((.20, .19, .18), (.56, .55, .52), t) * (.80 + .22 * r[..., 1])[..., None] * (.82 + .22 * big + .14 * f)[..., None]; save("Pavement", c, np.clip(h, 0, 1), .80 + .1 * f, 3)
def brick():
    e, r = tiles((24, 8), .5, 3, 61); t = sstep(2, 5.5, e + (noise(62, 20, 120) - .5) * 3); f = noise(63, 30, 400, slope=.5); h = t * (.65 + .2 * r[..., 0]) + .12 * f; b = mix((.36, .13, .085), (.58, .27, .17), r[..., 1]); c = np.where((r[..., 2] > .9)[..., None], b * .55, b) * (.8 + .4 * f)[..., None]; save("Brick", mix((.55, .52, .47), c, t), np.clip(h, 0, 1), .86 + .08 * f, 4)
def plain(name, base, amp, seed, st, r0, panel=None):
    a, b, f = noise(seed, 1, 8), noise(seed + 1, 10, 90), noise(seed + 2, 90, 500, slope=.3); h = .45 + .25 * (b - .5) + .3 * (f - .5); c = np.asarray(base) * (1 + amp * (a - .5) + amp * .6 * (b - .5) + amp * .4 * (f - .5))[..., None]
    if panel: e, r = tiles(panel, 0, 3, seed); t = sstep(1, 4, e); h = h * .4 + .5 * t; c = c * (.55 + .45 * t)[..., None] * (.93 + .12 * r[..., 0])[..., None]
    save(name, c, np.clip(h, 0, 1), r0 + .16 * (f - .5) + .12 * (b - .5), st)
def masks():
    g = lambda a, n: Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).save(OUT / f"T_{n}.png")
    d, e, i = cells(91, 60000); r = np.random.default_rng(92); m = i.max() + 1; a = r.uniform(0, 2 * np.pi, m)[i]; t = r.uniform(0, .42, m)[i]; n = np.stack([np.sin(t) * np.cos(a), np.sin(t) * np.sin(a), np.cos(t)], -1); g(n * .5 + .5, "Flakes_N")
    dirt = np.clip(.55 * noise(93, 1, 10) + .45 * noise(94, 8, 200, slope=.8), 0, 1); scr = np.zeros((N, N)); R = np.random.default_rng(95)
    for _ in range(420): x, y, an, L = R.uniform(0, N), R.uniform(0, N), R.normal(0, .5), R.uniform(20, 160); q = np.linspace(0, L, int(L * 1.5)); scr[(y + np.sin(an) * q).astype(int) % N, (x + np.cos(an) * q).astype(int) % N] = R.uniform(.3, 1)
    g(np.stack([dirt, gaussian_filter(scr, .6, mode="wrap") * 1.4, noise(96, 1, 7)], -1), "CarMasks"); g(np.stack([noise(97, 1, 5), noise(98, 4, 30), noise(99, 30, 300, slope=.4)], -1), "WorldNoise")
    fr = 8; n = 256; sh = np.zeros((n * 2, n * 4, 3)); rp = np.random.default_rng(100); dp = [(rp.uniform(0, n), rp.uniform(0, n), rp.random()) for _ in range(34)]; Y, X = np.mgrid[0:n, 0:n]                 # rain ripples, 4 x 2 flipbook
    for k in range(fr):
        h = np.zeros((n, n))
        for x, y, ph in dp: age = (k / fr + ph) % 1; dx = (X - x + n / 2) % n - n / 2; dy = (Y - y + n / 2) % n - n / 2; q = np.hypot(dx, dy); w = q - age * 26; h += np.sin(w * .9) * np.exp(-(w / 4.5) ** 2) * (1 - age) ** 1.5
        nx, ny = -(np.roll(h, -1, 1) - np.roll(h, 1, 1)) * .9, -(np.roll(h, -1, 0) - np.roll(h, 1, 0)) * .9; v = np.stack([nx, ny, np.ones_like(h)], -1); v /= np.linalg.norm(v, axis=-1, keepdims=True); sh[(k // 4) * n:(k // 4 + 1) * n, (k % 4) * n:(k % 4 + 1) * n] = v * .5 + .5
    g(sh, "Ripples_N"); h = sum(noise(101 + k, lo, hi, 512, 1.2) * a for k, (lo, hi, a) in enumerate(((2, 9, .6), (8, 40, .3), (30, 120, .12)))); s = 26.; v = np.stack([-(np.roll(h, -1, 1) - np.roll(h, 1, 1)) * s, -(np.roll(h, -1, 0) - np.roll(h, 1, 0)) * s, np.ones_like(h)], -1); v /= np.linalg.norm(v, axis=-1, keepdims=True); g(v * .5 + .5, "Water_N")
jobs = [asphalt, gravel, grass, rock, sand, pavement, brick, masks, lambda: plain("Plaster", (.80, .75, .66), .22, 70, 1.4, .86), lambda: plain("Concrete", (.56, .55, .53), .30, 75, 1.6, .82, (2, 1)), lambda: plain("Bark", (.24, .18, .13), .9, 80, 6, .92)]
if __name__ == "__main__":
    pick = [j for j in jobs if len(sys.argv) < 2 or j.__name__ in sys.argv[1:]]
    with ThreadPoolExecutor(4) as ex: list(ex.map(lambda j: j(), pick))
    print(len(list(OUT.glob("*.png"))), "textures")
