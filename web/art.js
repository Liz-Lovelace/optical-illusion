"use strict";
// Everything that gets drawn. A picture is a w x h byte mask, top row first: 255 is lit
// in the first frame, and the second frame is its exact inverse.
//
// Every pixel must be fully black or fully white, never an antialiased grey. Then each
// pixel does the same thing, just in opposite order, and they all look equally bright on
// any screen. A grey edge pixel would not change at all, and would show as a thin outline.
//
// Detail also has to be fine everywhere, with black and white in balance, or large areas
// would visibly flash.

// ---- tools -----------------------------------------------------------------

const mirror = pts => pts.map(([x, y]) => [960 - x, y]);

function spline(p, n = 16) {  // closed Catmull-Rom curve
    const out = [], N = p.length;
    for (let i = 0; i < N; i++) {
        const [a, b, c, d] = [p[(i + N - 1) % N], p[i], p[(i + 1) % N], p[(i + 2) % N]];
        for (let j = 0; j < n; j++) {
            const t = j / n;
            out.push([0, 1].map(k => 0.5 * (2 * b[k] + (c[k] - a[k]) * t
                + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t ** 3)));
        }
    }
    return out;
}

// Squared distance from every pixel to the nearest one where on[i] === want.
// Felzenszwalb & Huttenlocher's exact transform, columns then rows.
function distances(on, want, n) {
    const INF = 1e12, g = new Float64Array(n * n), f = new Float64Array(n), z = new Float64Array(n + 1), v = new Int32Array(n);
    for (let i = 0; i < g.length; i++) g[i] = on[i] === want ? 0 : INF;
    const pass = (start, stride) => {
        for (let q = 0; q < n; q++) f[q] = g[start + q * stride];
        let k = 0;
        v[0] = 0; z[0] = -INF; z[1] = INF;
        for (let q = 1; q < n; q++) {
            let s;
            while ((s = (f[q] + q * q - f[v[k]] - v[k] * v[k]) / (2 * (q - v[k]))) <= z[k]) k--;
            v[++k] = q; z[k] = s; z[k + 1] = INF;
        }
        k = 0;
        for (let q = 0; q < n; q++) {
            while (z[k + 1] < q) k++;
            g[start + q * stride] = (q - v[k]) ** 2 + f[v[k]];
        }
    };
    for (let x = 0; x < n; x++) pass(x, n);
    for (let y = 0; y < n; y++) pass(y * n, 1);
    return g;
}

// Signed distance to a shape's edge in pixels, positive outside.
function edgeDistance(on, n) {
    const out = distances(on, 1, n), inn = distances(on, 0, n), d = new Float32Array(n * n);
    for (let i = 0; i < d.length; i++) d[i] = on[i] ? 0.5 - Math.sqrt(inn[i]) : Math.sqrt(out[i]) - 0.5;
    return d;
}

// Rasterizes shapes, given in 960 x 960 art units, to an n x n array of 0 and 1.
// A shape is a list of points (a polygon), an SVG path string, or {line, width}.
function makeRaster(n) {
    const c = document.createElement("canvas"), k = n / 960;
    c.width = c.height = n;
    const g = c.getContext("2d", {willReadFrequently: true});
    g.lineCap = g.lineJoin = "round";
    return (...shapes) => {
        g.setTransform(1, 0, 0, 1, 0, 0);
        g.clearRect(0, 0, n, n);
        g.setTransform(k, 0, 0, k, 0, 0);
        for (const s of shapes) {
            const pts = s.line ?? s;
            const path = new Path2D(typeof s === "string" ? s : undefined);
            if (typeof s !== "string") pts.forEach(([x, y]) => path.lineTo(x, y));
            if (s.line) { g.lineWidth = s.width; g.stroke(path); }
            else { path.closePath(); g.fill(path); }
        }
        const px = g.getImageData(0, 0, n, n).data, on = new Uint8Array(n * n);
        for (let i = 0; i < on.length; i++) on[i] = px[4 * i + 3] > 127 ? 1 : 0;
        return on;
    };
}

// Evenly spaced lines along the level sets of d, light first.
const lines = (d, period) => ((d % period) + period) % period < period / 2 ? 1 : 0;

function hash(x, y) {  // pcg2d, as in the native version
    x = (Math.imul(x, 1664525) + 1013904223) | 0;
    y = (Math.imul(y, 1664525) + 1013904223) | 0;
    x = (x + Math.imul(y, 1664525)) | 0;
    y = (y + Math.imul(x, 1664525)) | 0;
    x ^= x >>> 16; y ^= y >>> 16;
    x = (x + Math.imul(y, 1664525)) | 0;
    y = (y + Math.imul(x, 1664525)) | 0;
    return (x ^ (x >>> 16)) >>> 0;
}

// The nearest of a set of points scattered one per t x t square: cell(x, y) returns its
// position and a random number of its own.
function scatter(t, seed) {
    const site = {x: 0, y: 0, rnd: 0};
    return (x, y) => {
        const ci = Math.floor(x / t), cj = Math.floor(y / t);
        let best = Infinity;
        for (let j = cj - 2; j <= cj + 2; j++) for (let i = ci - 2; i <= ci + 2; i++) {
            const h = hash(i + seed, j + seed);
            const sx = (i + (h >>> 1 & 1023) / 1023) * t, sy = (j + (h >>> 11 & 1023) / 1023) * t;
            const d = (x - sx) ** 2 + (y - sy) ** 2;
            if (d < best) { best = d; site.x = sx; site.y = sy; site.rnd = h; }
        }
        return site;
    };
}

// ---- base patterns: (x, y) in pixels -> 0 or 1. ----
// s is the size of a square cell, w x h the area to fill. Pixels are asked for row by row.

const PATTERNS = {
    squares: s => (x, y) => hash(Math.floor(x / s), Math.floor(y / s)) & 1 ^ 1,

    triangles: s => {
        const side = s * 1.55, height = side * Math.sqrt(3) / 2;
        return (x, y) => {
            const row = Math.floor(y / height), fy = y / height - row;
            const u = x / side + (row & 1 ? 0.5 : 0) + 8, col = Math.floor(u), fx = u - col;
            // Each row is cut into triangles pointing up and down.
            const left = fx < fy / 2, right = fx > 1 - fy / 2;
            return hash(left ? 2 * col - 1 : right ? 2 * col + 1 : 2 * col, row) & 1;
        };
    },

    // Truchet tiles: each has two quarter circles, turned at random. Colouring by the
    // parity of the corner they go round makes the curves join into blobs.
    curves: s => {
        const t = s * 1.5;
        return (x, y) => {
            const i = Math.floor(x / t), j = Math.floor(y / t);
            let fx = x / t - i;
            const fy = y / t - j, flip = hash(i, j) & 1;
            if (flip) fx = 1 - fx;
            const inside = Math.hypot(fx, fy) < 0.5 || Math.hypot(1 - fx, 1 - fy) < 0.5;
            return (i + j + flip + (inside ? 0 : 1)) & 1;
        };
    },

    // Broken glass: random cells, each black or white.
    shards: s => {
        const cell = scatter(s * 1.15, 50);
        return (x, y) => cell(x, y).rnd & 1;
    },

    // Every cell is a burst of wedges, from needle points at its middle to full width
    // at its rim. Wedges alternate, so black and white balance within each cell.
    splinters: s => {
        const cell = scatter(s * 4, 70);
        return (x, y) => {
            const c = cell(x, y), n = 8 + 2 * (c.rnd >>> 22 & 3);
            const a = (Math.atan2(y - c.y, x - c.x) / (2 * Math.PI) + 1) * n, i = Math.floor(a);
            // Each wedge border is moved at random, so some are thin and some thick.
            const border = k => k + ((hash(k % n, c.rnd & 0xffff) & 1023) / 1023 - 0.5) * 0.9;
            return (a < border(i) ? i + 1 : a >= border(i + 1) ? i : i + 1) & 1;
        };
    },

    // Random straight cuts across the whole picture; every cut swaps black and white.
    // All the pieces are sharp polygons of every size, from slivers to large chunks.
    cuts: (s, w, h) => {
        const R = Math.hypot(w, h) / 2, n = Math.round(Math.PI * R / (s * 0.95));
        const cuts = Array.from({length: n}, (_, i) => {
            const a = (i + (hash(i, 1) & 1023) / 1023) * Math.PI / n, d = ((hash(i, 2) & 65535) / 65535 * 2 - 1) * R;
            return [Math.cos(a), Math.sin(a), d + w / 2 * Math.cos(a) + h / 2 * Math.sin(a)];
        });
        const flips = new Uint8Array(w + 1), row = new Uint8Array(w);
        let current = -1;
        return (x, y) => {
            if (y !== current) {
                current = y;
                flips.fill(0);
                let v = 0;
                for (const [c, s, d] of cuts) {  // which side the first pixel is on, and the pixel where the row crosses
                    if (0.5 * c + y * s > d) v ^= 1;
                    if (Math.abs(c) < 1e-6) continue;
                    const at = Math.ceil((d - y * s) / c - 0.5);
                    if (at > 0 && at < w) flips[at] ^= 1;
                }
                for (let i = 0; i < w; i++) row[i] = v ^= flips[i];
            }
            return row[Math.floor(x)];
        };
    },

    // Two sizes of broken glass on top of each other; where both are white, black.
    fracture: s => {
        const big = scatter(s * 2.6, 90), small = scatter(s * 1.5, 130);
        return (x, y) => (big(x, y).rnd ^ small(x, y).rnd) & 1;
    },
};

// ---- drawings: n (size in pixels) -> function (i, x, y) -> 0, 1 or -1 for background ----
// Coordinates and sizes are in art units, where the drawing is 960 x 960.

// A grin between two arcs, with interlocking fangs.
function grin({x: cx, y, half, top, bottom, teeth, inset = 20, gap = 5}) {
    const arch = x => Math.max(0, 1 - ((x - cx) / half) ** 2);
    const up = x => y + top * arch(x), down = x => y + bottom * arch(x) ** 0.75;
    const xs = Array.from({length: 101}, (_, i) => cx - half + half * i / 50);
    const fangs = [], w = (half - inset) / teeth, first = cx - half + inset;
    for (let i = 0; i < teeth; i++) {
        const m = first + (2 * i + 1) * w;
        fangs.push([[m - w + gap, up(m - w) - 2], [m + w - gap, up(m + w) - 2], [m, up(m) + 0.74 * (down(m) - up(m))]]);
    }
    for (let i = 1; i < teeth; i++) {
        const m = first + 2 * i * w;
        fangs.push([[m - w + gap, down(m - w) + 2], [m + w - gap, down(m + w) + 2], [m, down(m) - 0.66 * (down(m) - up(m))]]);
    }
    return {mouth: [...xs.map(x => [x, up(x)]), ...xs.map(x => [x, down(x)]).reverse()], fangs};
}

// A pointed oval around (cx, cy).
function almond(cx, cy, halfW, halfH, n = 40) {
    const arc = s => Array.from({length: n + 1}, (_, i) => {
        const t = 2 * i / n - 1;
        return [cx + s * t * halfW, cy - s * halfH * (1 - t * t)];
    });
    return [...arc(1), ...arc(-1)];
}

// Rings of alternating blocks, like a roulette wheel. dx, dy from the middle.
const roulette = (dx, dy, rays, band) =>
    (Math.floor((Math.atan2(dy, dx) / Math.PI + 1) * rays / 2) + Math.floor(Math.hypot(dx, dy) / band)) & 1;

const ellipse = (cx, cy, rx, ry) => Array.from({length: 60}, (_, i) =>
    [cx + rx * Math.cos(i * Math.PI / 30), cy + ry * Math.sin(i * Math.PI / 30)]);

const DRAWINGS = {
    skull(n, {period = 30, outline = 10} = {}) {
        const k = n / 960, raster = makeRaster(n), P = period * k, R = outline * k;
        const half = [[480, 18], [600, 28], [708, 84], [778, 180], [796, 290], [776, 385], [790, 470],
                      [776, 560], [742, 650], [676, 732], [584, 786]];
        const head = spline([...half, [480, 800], ...mirror(half.slice(1)).reverse()]);
        const eye = spline([[432, 418], [395, 340], [320, 282], [226, 246], [222, 330], [262, 408], [336, 448], [400, 446]]);
        const nose = [[472, 448], [452, 486], [428, 530], [446, 546], [472, 526]];
        const {mouth, fangs} = grin({x: 480, y: 560, half: 218, top: 62, bottom: 186, teeth: 6});
        const inMouth = raster(mouth), holes = raster(eye, mirror(eye), nose, mirror(nose), mouth);
        const dHead = edgeDistance(raster(head), n), dHoles = edgeDistance(holes, n), dFang = edgeDistance(raster(...fangs), n);
        return (i, x, y) => {
            for (const px of [334, 626]) {
                const r = Math.hypot(x - px * k, y - 366 * k);
                if (r < 1.5 * P) return lines(r + P / 2, P);
            }
            if (inMouth[i] && dFang[i] < R) return dFang[i] < 0 && dFang[i] > -1.3 * R ? 1 : 0;
            if (dHead[i] < 0 && !holes[i]) return lines(Math.min(dHoles[i], -dHead[i]), P);
            return -1;
        };
    },

    // A reptile eye: the iris is a dartboard, the pupil a slit.
    eye(n, {period = 32, cx = 480, cy = 480, size = 1, rays = 40} = {}) {
        const k = n / 960, raster = makeRaster(n), P = period * k;
        const lids = almond(cx, cy, 440 * size, 285 * size);
        const dLids = edgeDistance(raster(lids), n), dSlit = edgeDistance(raster(almond(cx, cy, 1, 1).map(
            ([x, y]) => [cx + (y - cy) * 52 * size, cy + (x - cx) * 190 * size])), n);
        const iris = 225 * size * k, band = iris / 5;
        return (i, x, y) => {
            const dx = x - cx * k, dy = y - cy * k, r = Math.hypot(dx, dy);
            if (dLids[i] < 0) {
                if (dSlit[i] < P / 2) return lines(dSlit[i] + P / 2, P);
                if (r < iris) return roulette(dx, dy, rays, band);
                return lines(Math.min(r - iris, -dLids[i]), P);
            }
            return dLids[i] < 2.5 * P ? lines(dLids[i] + P / 2, P) : -1;  // folds of the eyelids
        };
    },

    // fit = [scale, top]: shrinks the cat and puts its ears at that height.
    cat(n, {period = 30, outline = 9, fit = [1, 40]} = {}) {
        const k = n / 960, P = period * k, R = outline * k, rasterArt = makeRaster(n);
        const place = ([x, y]) => [480 + (x - 480) * fit[0], fit[1] + (y - 40) * fit[0]];
        const raster = (...shapes) => rasterArt(...shapes.map(p => p.map(place)));
        const half = [[480, 190], [590, 176], [690, 150], [800, 40], [850, 200], [872, 350], [900, 500], [868, 660], [760, 800], [620, 880]];
        const head = spline([...half, [480, 900], ...mirror(half.slice(1)).reverse()]);
        const eyes = [320, 640].map(x => ellipse(x, 400, 104, 88));
        const nose = [[440, 520], [520, 520], [480, 566]];
        const {mouth, fangs} = grin({x: 480, y: 560, half: 350, top: 92, bottom: 270, teeth: 9, inset: 16});
        const slits = [320, 640].map(x => almond(0, 0, 1, 1).map(([a, b]) => [x + b * 24, 400 + a * 84]));
        const inMouth = raster(mouth), inEyes = raster(...eyes);
        const dHead = edgeDistance(raster(head), n), dHoles = edgeDistance(raster(...eyes, nose, mouth), n);
        const dFang = edgeDistance(raster(...fangs), n), dSlit = edgeDistance(raster(...slits), n);
        return (i, x, y) => {
            if (inEyes[i]) {
                if (dSlit[i] < P / 2) return lines(dSlit[i] + P / 2, P);
                const [ex, ey] = place([x < 480 * k ? 320 : 640, 400]);
                return roulette(x - ex * k, (y - ey * k) * 1.18, 24, 21 * fit[0] * k);
            }
            if (inMouth[i]) return dFang[i] < 0 && dFang[i] > -1.3 * R ? 1 : 0;
            if (dHead[i] < 0) return lines(Math.abs(dHoles[i]) < -dHead[i] ? dHoles[i] : -dHead[i], P);
            return -1;
        };
    },

    // A clawed hand pressed against the screen, with an eye in the palm.
    hand(n, {period = 32} = {}) {
        const k = n / 960, raster = makeRaster(n), P = period * k;
        const fingers = [  // knuckle, joint, tip
            [[330, 560], [236, 360], [196, 190]], [[430, 520], [404, 280], [396, 110]],
            [[530, 520], [574, 290], [600, 130]], [[620, 570], [728, 390], [784, 250]],
            [[600, 770], [760, 680], [868, 560]]];
        const shapes = [ellipse(480, 660, 196, 186), {line: [[480, 780], [480, 1000]], width: 250}];
        for (const [a, b, c] of fingers) {
            shapes.push({line: [a, b], width: 104}, {line: [b, c], width: 86});
            const len = Math.hypot(c[0] - b[0], c[1] - b[1]), ux = (c[0] - b[0]) / len, uy = (c[1] - b[1]) / len;
            shapes.push([[c[0] - uy * 43, c[1] + ux * 43], [c[0] + uy * 43, c[1] - ux * 43], [c[0] + ux * 105, c[1] + uy * 105]]);
        }
        const dHand = edgeDistance(raster(...shapes), n);
        const palm = DRAWINGS.eye(n, {period: 26, cx: 480, cy: 660, size: 0.34, rays: 16});
        const dEye = edgeDistance(raster(almond(480, 660, 440 * 0.34, 285 * 0.34)), n);
        return (i, x, y) => {
            if (dEye[i] < 0) return palm(i, x, y);
            if (dHand[i] < 0) return lines(Math.min(-dHand[i], dEye[i]), P);
            return dHand[i] < P / 2 ? 0 : -1;  // a dark edge, to lift it off the background
        };
    },

    // "LIZ LOVELACE" in Lato Heavy, as outlines, so it looks the same everywhere.
    name(n, {outline = 10} = {}) {
        const NAME = "M97.5 907.1H131.7V922H79.3V833.7H97.5ZM161.2 922H142.8V833.7H161.2ZM241.4 833.7V840.4Q241.4 841.8 240.9 843.2Q240.4 844.6 239.6 845.8L196 907.7H240.1V922H172.6V914.9Q172.6 913.6 173 912.4Q173.4 911.1 174.2 910.1L217.9 848H175.7V833.7ZM300.8 907.1H334.9V922H282.5V833.7H300.8ZM431.4 877.8Q431.4 887.5 428.1 895.8Q424.9 904 418.9 910.1Q413 916.1 404.7 919.5Q396.3 923 386.2 923Q376 923 367.7 919.5Q359.3 916.1 353.4 910.1Q347.4 904 344.1 895.8Q340.9 887.5 340.9 877.8Q340.9 868.1 344.1 859.9Q347.4 851.6 353.4 845.6Q359.3 839.6 367.7 836.1Q376 832.7 386.2 832.7Q396.3 832.7 404.7 836.1Q413 839.6 418.9 845.6Q424.9 851.7 428.1 859.9Q431.4 868.2 431.4 877.8ZM412.7 877.8Q412.7 870.9 410.9 865.4Q409.1 859.9 405.6 856Q402.2 852.1 397.3 850.1Q392.4 848 386.2 848Q380 848 375 850.1Q370.1 852.1 366.7 856Q363.2 859.9 361.4 865.4Q359.6 870.9 359.6 877.8Q359.6 884.8 361.4 890.3Q363.2 895.8 366.7 899.7Q370.1 903.5 375 905.5Q380 907.6 386.2 907.6Q392.4 907.6 397.3 905.5Q402.2 903.5 405.6 899.7Q409.1 895.8 410.9 890.3Q412.7 884.8 412.7 877.8ZM434.4 833.7H449.2Q451.5 833.7 453 834.8Q454.5 835.9 455.3 837.7L474.4 888.6Q475.5 891.4 476.5 894.8Q477.6 898.2 478.4 901.9Q479.2 898.2 480.2 894.8Q481.2 891.4 482.3 888.6L501.3 837.7Q501.9 836.2 503.4 834.9Q505 833.7 507.3 833.7H522.1L486.5 922H470ZM586.5 833.7V848H548.6V870.7H578.1V884.5H548.6V907.7H586.5V922H530.2V833.7ZM618.4 907.1H652.5V922H600.1V833.7H618.4ZM741 922H726.8Q724.4 922 722.9 920.9Q721.4 919.7 720.7 918L714.8 901.1H679.6L673.6 918Q673 919.5 671.5 920.8Q669.9 922 667.6 922H653.3L687.8 833.7H706.5ZM684 888.5H710.3L700.8 861.4Q699.9 859.3 699 856.4Q698 853.6 697.1 850.3Q696.2 853.6 695.3 856.5Q694.4 859.4 693.6 861.6ZM809.3 900.3Q810.8 900.3 811.8 901.4L819.1 909.1Q813.7 915.9 805.8 919.4Q797.8 923 786.9 923Q777 923 769 919.6Q761.1 916.2 755.6 910.2Q750.1 904.2 747.1 895.9Q744.1 887.6 744.1 877.8Q744.1 871.2 745.5 865.3Q747 859.4 749.7 854.4Q752.4 849.4 756.3 845.4Q760.2 841.3 765 838.5Q769.9 835.7 775.7 834.2Q781.4 832.7 787.9 832.7Q792.8 832.7 797.1 833.6Q801.5 834.4 805.3 835.9Q809 837.4 812.2 839.6Q815.4 841.8 818 844.3L811.8 852.7Q811.3 853.5 810.4 854.1Q809.6 854.7 808.1 854.7Q806.7 854.7 805.2 853.7Q803.7 852.7 801.5 851.4Q799.4 850.1 796.1 849.1Q792.8 848 787.9 848Q782.3 848 777.7 850Q773.1 852.1 769.7 855.9Q766.4 859.7 764.6 865.2Q762.8 870.7 762.8 877.8Q762.8 884.9 764.8 890.5Q766.7 896.1 770.2 899.9Q773.6 903.7 778.2 905.7Q782.8 907.7 788 907.7Q791.1 907.7 793.7 907.4Q796.2 907.1 798.4 906.4Q800.5 905.6 802.4 904.5Q804.4 903.3 806.3 901.5Q807 901 807.7 900.6Q808.4 900.3 809.3 900.3ZM885.6 833.7V848H847.8V870.7H877.2V884.5H847.8V907.7H885.6V922H829.4V833.7Z";
        const R = outline * n / 960, d = edgeDistance(makeRaster(n)(NAME), n);
        return i => d[i] >= 2 * R ? -1 : d[i] < R && d[i] >= 0 ? 0 : 1;
    },
};

// ---- putting it together ---------------------------------------------------

// Fills the w x h box at (left, top): a base pattern with square drawings centred on it.
function fillBox(out, stride, {left, top, w, h, pattern, cell, drawings}) {
    const n = Math.min(w, h), ox = (w - n) >> 1, oy = (h - n) >> 1, back = PATTERNS[pattern](cell, w, h);
    const draw = drawings.map(d => typeof d === "string" ? DRAWINGS[d](n) : DRAWINGS[d[0]](n, d[1]));
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
        const ax = x - ox, ay = y - oy;
        let v = -1;
        if (ax >= 0 && ax < n && ay >= 0 && ay < n)
            for (const d of draw) if ((v = d(ay * n + ax, ax + 0.5, ay + 0.5)) >= 0) break;
        if (v < 0) v = back(x + 0.5, y + 0.5);
        out[(top + y) * stride + left + x] = 255 * v;
    }
}

// 23 px on a 1200 px screen.
const cellSize = (w, h) => Math.max(2, Math.round(Math.min(w, h) / 52));

// Keys 1-4 switch between these while it runs.
const BACKGROUNDS = ["splinters", "cuts", "fracture", "shards"];

const PICTURES = {
    cat(w, h, pattern = BACKGROUNDS[0]) {
        const out = new Uint8Array(w * h);
        fillBox(out, w, {left: 0, top: 0, w, h, pattern, cell: cellSize(w, h),
                         drawings: ["name", ["cat", {fit: [0.91, 16]}]]});
        return out;
    },

    skull(w, h, pattern = "squares") {
        const out = new Uint8Array(w * h);
        fillBox(out, w, {left: 0, top: 0, w, h, pattern, cell: cellSize(w, h), drawings: ["name", "skull"]});
        return out;
    },

    // Test sheet: four drawings, each on a different base pattern.
    ideas(w, h) {
        const out = new Uint8Array(w * h), x = w >> 1, y = h >> 1, cell = cellSize(w, h);
        fillBox(out, w, {left: 0, top: 0, w: x, h: y, pattern: "squares", cell, drawings: ["skull"]});
        fillBox(out, w, {left: x, top: 0, w: w - x, h: y, pattern: "triangles", cell, drawings: ["eye"]});
        fillBox(out, w, {left: 0, top: y, w: x, h: h - y, pattern: "curves", cell, drawings: ["cat"]});
        fillBox(out, w, {left: x, top: y, w: w - x, h: h - y, pattern: "shards", cell, drawings: ["hand"]});
        return out;
    },
};
