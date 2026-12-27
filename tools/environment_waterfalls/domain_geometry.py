"""Original R15 waterfall geometry design for two scoped Domain actors.

Coordinates are in actor-local units. The two placements below use only
crest/foot extent measurements of the provided scene. The sheet, folded
ribbons, impact roll and UV charts are original procedural geometry.
No existing actor display list, game texture or collision is distributed.

This is a review generator, not yet bound to an actor.
"""
import numpy as np

# (center X, inlet Y, basin Y, inlet Z, basin Z, width at crest, width at foot)
PROFILES = (
    (-1963., 8820., 0., -10056., -8834., 1600., 2400.),
    (-6411., -1261., -2161., 7367., 8301., 1600., 1744.),
)


def make(profile, lanes=32):
    x0, top, base, back, front, crest_width, foot_width = profile
    span = front-back
    H = top-base
    s = np.linspace(-1., 1., lanes+1)
    q = np.arange(lanes+1)/lanes
    edge = np.clip((1-abs(s))*6, 0, 1)
    ridge = (np.sin(q*31+.3)*.52+np.cos(q*67+.8)*.28+np.sin(q*117)*.20)*edge
    bend = (np.sin(q*14+1.1)*.55+np.cos(q*49)*.45)*edge
    channel = np.clip(.49+.52*ridge+.24*bend, .06, .94)
    # A rounded, slightly gathered upper lip, then a curved falling
    # sheet with genuine depth between the vertical ribbons. The toe
    # expands and turns out into the whitewater roll.
    ts = np.array([0,.002,.008,.018,.034,.055,.085,.12,.16,.21,.27,.34,.42,.51,.61,.72,.82,.90,.96,1.])
    rows = []
    for t in ts:
        travel=(1-np.exp(-2.6*np.sqrt(t)))/(1-np.exp(-2.6))
        width=crest_width+(foot_width-crest_width)*(t**.77)
        xx=x0+s*width*.5+crest_width*.022*bend*np.sin(np.pi*t)
        yy=top-H*t+min(crest_width*.05,H*.025)*ridge*np.sin(np.pi*t)
        zz=back+span*travel+min(span*.32,crest_width*.17)*ridge*np.sin(np.pi*t)**.7
        zz+=min(span*.17,crest_width*.13)*bend*t**3*(1-t)*4
        # Texture coordinates carry long, uninterrupted flow paths.
        uv=np.column_stack([q*1.35+.024*ridge, np.full(q.shape,t*2.75)+.055*bend*t])
        aeration=np.clip(.14+.70*t**.46+.30*channel+.12*ridge,0,1)
        alpha=.92-.09*(t**6)+.06*channel
        alpha*=.17+.83*edge
        rows.append(np.column_stack([xx,yy,zz,uv,aeration,alpha]))
    sheet=np.stack(rows,axis=1)
    # The impact crest is a low, rounded cross-section that fades away
    # from the foot; it is not a floating flat quad.
    apron=[]
    spread=min(foot_width*.40,max(span*.39,H*.10))
    roll=np.minimum(H*.06,foot_width*.09)
    for t in np.linspace(0,1,8):
        xx=x0+s*(foot_width*.53+spread*.44*t)
        yy=base+roll*np.sin(np.pi*t)**1.25*(.67+.27*channel)
        zz=front-spread*.14+spread*t+spread*.07*ridge*np.sin(np.pi*t)
        uv=np.column_stack([q*2.4,.20+np.full(q.shape,t*1.3)+ridge*.05])
        alpha=np.sin(np.pi*t)**.66*edge*(.55+.37*channel)
        apron.append(np.column_stack([xx,yy,zz,uv,np.full(q.shape,.99),alpha]))
    impact=np.stack(apron,axis=1)
    for g in (sheet,impact):
        assert np.isfinite(g).all() and np.max(abs(g[...,:3]))<32767
        u=g[1:,:-1,:3]-g[:-1,:-1,:3]
        v=g[:-1,1:,:3]-g[:-1,:-1,:3]
        assert np.linalg.norm(np.cross(u,v),axis=-1).min()>0
    return sheet,impact


def triangles(grid):
    a,b,c,d=grid[:-1,:-1],grid[1:,:-1],grid[1:,1:],grid[:-1,1:]
    return np.stack([a,b,c,a,c,d],axis=2).reshape(-1,7)


if __name__=='__main__':
    for profile in PROFILES:
        grids=make(profile)
        print([(g.shape, g[...,:3].min((0,1)).round(2), g[...,:3].max((0,1)).round(2),
                len(triangles(g))//3) for g in grids])


def splash_lobes(profile, count=11):
    """Small breaking sheets at the basin; all geometry pinches and fades."""
    x0, top, base, back, front, crest_width, foot_width = profile
    H=top-base
    scale=min(foot_width*.16,H*.13)
    rows=[]
    for i in range(count):
        q=(i+.5)/count
        center=x0+(q-.5)*foot_width*.94
        seed=.5+.5*np.sin(i*2.39996)
        direction=.70*np.sin(i*2.39996)
        width=scale*(.27+.24*seed)
        h=scale*(.54+.54*seed)
        station=[]
        for t in np.linspace(0,1,10):
            s=np.linspace(-1,1,7)
            x=center+direction*scale*t+width*s*(1-.65*t)
            y=base+h*(4*t*(1-t))**.85*(1-.25*s*s)
            z=front+scale*(.09+(.85+.25*seed)*t)+width*s*direction*.45
            a=(np.sin(np.pi*t)**.7)*(.45+.42*seed)*(1-s*s)
            station.append(np.column_stack([x,y,z,(s+1)*.5,np.full(s.shape,t),np.ones(s.shape),a]))
        g=np.stack(station,axis=1)
        assert np.isfinite(g).all()
        rows.append(g)
    return rows
