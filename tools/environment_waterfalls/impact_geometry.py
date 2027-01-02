"""Original waterfall-impact motion design, in normalized scene units.

Independent of the accepted falling-sheet mesh. Bounded deterministic emitters,
short ballistic spray and irregular rolling water sheets; no game assets.
Review-only until bound to the runtime actor and actual basin collision.
"""
from dataclasses import dataclass
import numpy as np


@dataclass(frozen=True)
class Impact:
    x: float
    z: float
    width: float
    drop: float
    strength: float = 1.0
    seed: int = 21

    @property
    def scale(self):
        # Taller/narrower falls hit harder per unit width. Avoid meter-high
        # white balloons even at the tallest basin.
        return np.clip(.15 * self.width + .065 * np.sqrt(self.drop), .18, .72)

    @property
    def reach(self):
        return np.clip(.30 * self.width + .13 * np.sqrt(self.drop), .55, 1.95)


class Spray:
    """Fixed-size emitter, deterministically evaluated from time.

    Each emitted particle starts at the contact line, has a gravity-driven
    lifetime, then fades before returning to the water. Mist is shorter and
    less opaque. No movement is tied to the camera, and rate is time based.
    """
    def __init__(self, impact):
        self.impact = impact
        i = impact
        rng = np.random.default_rng(i.seed)
        n = int(np.clip(i.width * 165, 140, 650))
        self.n = n
        self.seeds = rng.uniform(0, 1, (n, 9))
        s = self.seeds
        self.mist = s[:, 7] < .32
        self.origin = np.column_stack((
            i.x + (s[:, 0] - .5) * i.width * .96,
            np.full(n, .012),
            i.z + (s[:, 1] - .38) * i.scale * .29))
        self.edge = np.clip(1 - np.abs(s[:, 0] - .5) * .86, .55, 1.)
        vy = (1.65 + 1.93 * s[:, 2]) * np.sqrt(i.scale)
        # Tall sheets have a greater impact speed per unit width; cap the
        # rebound so spray stays short even at the largest profiles.
        vy *= np.clip(np.sqrt(i.drop / 3.), 1., 1.52)
        vy = np.minimum(vy, 3.18)
        vy[self.mist] *= .77
        vx = (s[:, 3] - .5) * 2.6 * i.scale
        vz = (.44 + 1.65 * s[:, 4]) * i.scale
        # Spray emission is ballistic, not floating upwards indefinitely.
        self.gravity = 6.1
        self.velocity = np.column_stack((vx, vy, vz))
        self.life = np.maximum(.12, 2 * vy / self.gravity)
        self.period = self.life * (1.11 + .65 * s[:, 5])
        self.phase = self.period * s[:, 6]
        self.radius = i.scale * (.016 + .028 * s[:, 8])
        self.radius[self.mist] *= 4.2

    def frame(self, time, strength=1.):
        age = np.mod(time + self.phase, self.period)
        life = self.life
        q = age / life
        visible = q < 1.
        opacity = np.clip(q * 18, 0, 1) * np.clip((1 - q) * 6, 0, 1)
        opacity *= np.where(self.mist, .28, .76) * self.edge * strength
        opacity *= visible
        p = self.origin + self.velocity * age[:, None]
        p[:, 1] -= .5 * self.gravity * age**2
        v = self.velocity.copy()
        v[:, 1] -= self.gravity * age
        # Fine aerosol expands as its droplets disperse, rather than popping.
        radius = self.radius * np.where(self.mist, 1. + q * 1.6, 1. - q * .34)
        keep = (opacity > .006) & (p[:, 1] >= .002)
        return p[keep], v[keep], radius[keep], opacity[keep], self.mist[keep]


def rolling_sheets(impact, time, strength=1., count=None):
    """Small staggered breaking tongues, irregular and short-lived.

    These are thin folded surfaces fed by the contact region, not repeated
    spheres or standing spikes. Each tongue rises, folds forward and falls.
    """
    i = impact
    rng = np.random.default_rng(i.seed + 501)
    count = count or max(7, min(26, int(i.width * 7)))
    seeds = rng.uniform(0, 1, (count, 7))
    dx = (seeds[:, 0] - .5) * i.width * .97
    grids = []
    for j, a in enumerate(seeds):
        # Distinct lifetimes and launch phase; same sequence at any FPS.
        period = .55 + .55 * a[1]
        life = (time / period + a[2]) % 1.
        amp = np.sin(np.pi * life)**1.6
        u = np.linspace(-1., 1., 6)
        rows = []
        for t in np.linspace(0, 1, 8):
            radius = i.scale * (.10 + .13 * a[3]) * (1. + .3*t)
            wriggle = np.sin(u*7 + a[4]*6 + time*5) * .18
            x = i.x + dx[j] + u * radius + (a[5]-.5)*i.scale*.72*t
            height = i.scale * (.26 + .69*a[3]) * amp
            y = .017 + height * np.sin(np.pi*t)**1.25 * (1 - .42*u*u + wriggle)
            z = i.z + i.scale*(.025 + t*(.38 + .65*a[6])) + u*u*.09*i.scale
            alpha = strength * (.39 + .27*a[4]) * amp * np.sin(np.pi*t)**.6 * (1-u*u)**.65
            rows.append(np.column_stack((x,y,z,(u+1)*.5,np.full(len(u),t),
                                         np.full(len(u),1.),alpha)))
        grids.append(np.stack(rows,axis=1))
    return grids


def _test():
    i = Impact(0., .72, 2.45, 5.5)
    sprinkler = Spray(i)
    for t in np.linspace(0., 10., 120):
        p,v,r,a,m = sprinkler.frame(t)
        assert len(p) <= sprinkler.n and np.isfinite(p).all() and np.isfinite(v).all()
        assert (p[:,1] >= 0.).all() and (p[:,1] < 1.).all()
        assert (r > 0.).all() and (a > 0.).all() and (a <= 1.).all()
        assert len(sprinkler.frame(t,0.)[0]) == 0
        for grid in rolling_sheets(i,t):
            assert np.isfinite(grid).all() and np.max(grid[...,1]) < 1.
            assert np.min(grid[...,6]) >= 0. and np.max(grid[...,6]) <= 1.
    a = sprinkler.frame(1.25)
    b = sprinkler.frame(1.25)
    assert all(np.array_equal(x,y) for x,y in zip(a,b))
    assert not np.array_equal(a[0],sprinkler.frame(1.3)[0])
    main = Impact(0., .68, 3.65, 3.55, seed=21)
    side = Impact(3.39, .62, 1.28, 2.38, seed=77)
    lower = Impact(0., 3.1, 5.8, 2.99, seed=38)
    for emitter in [main, side, lower]:
        spray = Spray(emitter)
        for time in np.linspace(0, 3, 30):
            p,v,r,a,m = spray.frame(time,1.)
            assert len(p) <= spray.n and np.isfinite(p).all() and (p[:,1] < 1.).all()
            assert len(spray.frame(time,0.)[0]) == 0
            assert all((grid[...,6] == 0.).all() for grid in rolling_sheets(emitter,time,0.))
    assert len(Spray(side).frame(2.,1.)[0]) > 0
    assert len(Spray(main).frame(2.,0.)[0]) == 0
    print("PASS bounded spray, deterministic motion, ballistic lifetime, finite sheets, zero-strength shutoff")
    print("PASS tall/lower and independent River entrance/side emitters")


if __name__ == "__main__":
    _test()
