"""Built-in patterns for the sgweb player, generated as theta-rho points.

Each preset is a function of its parameters returning [(theta, rho), ...]:
theta in cumulative radians (0 = +x, anticlockwise positive, as the preview
draws it), rho from 0 at the centre to 1 at the edge of the drawing area.

Playback joins points with straight lines in (theta, rho), i.e. spiral
segments, so curves defined in x/y are subdivided finely enough that those
segments stay close to the straight x/y chords.
"""

import math

TWO_PI = 2 * math.pi


def _subdivide(xy, max_len):
    out = [xy[0]]
    for (x0, y0), (x1, y1) in zip(xy, xy[1:]):
        n = max(1, math.ceil(math.hypot(x1 - x0, y1 - y0) / max_len))
        for k in range(1, n + 1):
            out.append((x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n))
    return out


def _xy_to_thr(xy, max_len=0.01, min_len=0.002):
    """x/y in table radii -> theta-rho, unwrapping theta so it is cumulative."""
    pts, prev_a, theta = [], None, 0.0
    last = None
    for x, y in _subdivide(xy, max_len):
        if last and math.hypot(x - last[0], y - last[1]) < min_len:
            continue
        last = (x, y)
        a = math.atan2(y, x)
        if prev_a is None:
            theta = a
        else:
            d = a - prev_a
            if d > math.pi:
                d -= TWO_PI
            elif d <= -math.pi:
                d += TWO_PI
            theta += d
        prev_a = a
        pts.append((theta, math.hypot(x, y)))
    return pts


def _rotate(xy, deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return [(x * c - y * s, x * s + y * c) for x, y in xy]


def farris(A=1, B=6, C=14, scale=25, rotation=0):
    """Frank Farris's "mystery curve", as in markroland's sand-table pattern
    maker: z(t) = e^(iAt) + e^(iBt)/2 + i e^(-iCt)/3, 1000 samples a turn,
    scale as a percentage of the table diameter, and a base rotation that
    starts the curve on the x axis."""
    k = 2 * scale / 100  # the maker scales by the table diameter; rho is in radii
    n = 1000
    xy = []
    for s in range(n + 1):  # include t = 2*pi so the curve closes
        t = TWO_PI * s / n
        xy.append((k * (math.cos(A * t) + math.cos(B * t) / 2 + math.sin(C * t) / 3),
                   k * (math.sin(A * t) + math.sin(B * t) / 2 + math.cos(C * t) / 3)))
    return _xy_to_thr(_rotate(xy, rotation - math.degrees(math.atan2(1 / 3, 1.5))))


def spiral(turns=20, rho_start=0, rho_end=1, points_per_turn=8):
    """Archimedean spiral: rho changes linearly with theta, so it is drawn
    exactly whatever the point spacing (points only pace the progress bar).
    From the centre outwards with rho_start 0, rho_end 1, it erases the table."""
    n = max(1, round(turns * points_per_turn))
    return [(TWO_PI * turns * i / n, rho_start + (rho_end - rho_start) * i / n) for i in range(n + 1)]


def rose(n=5, d=4, scale=90, rotation=0):
    """Rhodonea (rose) curve r = cos(n/d * t), traced over d full turns."""
    kk = n / d
    a = scale / 100
    steps = 500 * d  # _xy_to_thr subdivides to 0.01 anyway
    xy = []
    for s in range(steps + 1):
        t = TWO_PI * d * s / steps
        r = a * math.cos(kk * t)
        xy.append((r * math.cos(t), r * math.sin(t)))
    return _xy_to_thr(_rotate(xy, rotation))


def _p(key, label, lo, hi, default, step):
    return {"key": key, "label": label, "min": lo, "max": hi, "default": default, "step": step}


PRESETS = {
    "farris": {"name": "Farris curve", "fn": farris, "params": [
        _p("A", "A coefficient", 0, 20, 1, 1),
        _p("B", "B coefficient", 0, 20, 6, 1),
        _p("C", "C coefficient", 0, 20, 14, 1),
        _p("scale", "Scale (% of diameter)", 0, 100, 25, 1),
        _p("rotation", "Rotation (degrees)", -180, 180, 0, 1),
    ]},
    "spiral": {"name": "Spiral (erase)", "fn": spiral, "params": [
        _p("turns", "Turns", 1, 200, 20, 1),
        _p("rho_start", "Start rho", 0, 1, 0, 0.05),
        _p("rho_end", "End rho", 0, 1, 1, 0.05),
    ]},
    "rose": {"name": "Rose (rhodonea)", "fn": rose, "params": [
        _p("n", "Petal numerator n", 1, 20, 5, 1),
        _p("d", "Denominator d", 1, 10, 4, 1),
        _p("scale", "Scale (% of radius)", 0, 100, 90, 1),
        _p("rotation", "Rotation (degrees)", -180, 180, 0, 1),
    ]},
}


def catalogue():
    """The presets and their parameters, for the page (functions left out)."""
    return [{"key": k, "name": v["name"], "params": v["params"]} for k, v in PRESETS.items()]


def generate(key, values):
    """Points and a display name for preset `key` with parameter `values`."""
    p = PRESETS[key]
    args = {}
    for spec in p["params"]:
        v = float(values.get(spec["key"], spec["default"]))
        v = min(max(v, spec["min"]), spec["max"])
        args[spec["key"]] = int(v) if float(spec["step"]).is_integer() else v
    if key == "rose":
        args["d"] = max(1, args["d"])
    points = p["fn"](**args)
    label = ", ".join(f"{k}={v:g}" for k, v in args.items())
    return points, f"{p['name']} ({label})"
