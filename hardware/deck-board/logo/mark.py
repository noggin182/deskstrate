"""Redraw the D and its crossing arrows from exact geometry (run after trace.py): even line widths and even gaps. Sizes in mm at 26 mm wide."""
import re,numpy as np,math
from shapely.geometry import Polygon,LineString,Point,box
from shapely.ops import unary_union
from shapely import affinity
P='D:/Projects/deck-board/logo/'; U=26/5400
W,GAP=50*U,53*U
def bend(pts,r):   # polyline with rounded bends
    out=[pts[0]]
    for a,b,c in zip(pts,pts[1:],pts[2:]):
        a,b,c=map(np.array,(a,b,c)); u=(a-b)/np.linalg.norm(a-b); v=(c-b)/np.linalg.norm(c-b); th=math.acos(u@v); t=r/math.tan(th/2); m=(u+v)/np.linalg.norm(u+v); o=b+m*r/math.sin(th/2)
        s,e=b+u*t-o,b+v*t-o; A=math.atan2(s[1],s[0]); d=(math.atan2(e[1],e[0])-A+math.pi)%(2*math.pi)-math.pi
        out+=[tuple(o+r*np.array([math.cos(A+d*k/24),math.sin(A+d*k/24)])) for k in range(25)]
    return LineString(out+[pts[-1]])
def mark(cy):
    R=lambda y: Point(77.5*U,y).buffer(77.5*U,90).difference(Point(77.5*U,y).buffer(35*U,90))
    d=160*U; yt,yb=cy-d,cy+d; x0=240*U; ay=32*U   # arrows sit 32 units inside the rings' lines
    hole=unary_union([Point(77.5*U,y).buffer(60*U) for y in(yt,yb)])
    run=lambda ya,s: bend([(77.5*U,ya),(x0,ya),(x0+2*d-ay,ya+s*(2*d-ay)),(640*U,ya+s*(2*d-ay))],70*U)
    over,under=run(yb,-1),run(yt,1)
    body=lambda l: l.buffer(W/2,cap_style='flat',quad_segs=32).difference(hole)
    head=lambda y: Polygon([(616*U,y-79*U),(616*U,y+79*U),(748*U,y)])
    ov=unary_union([body(over),R(yb),head(yb-2*d+ay)]); un=unary_union([body(under),R(yt),head(yt+2*d-ay)])
    diag=lambda s:LineString([(400*U-1,cy-s*1),(400*U+1,cy+s*1)])
    un=un.difference(diag(-1).buffer(W/2+GAP))
    return unary_union([ov,un]),unary_union([diag(1),diag(-1)]).buffer(W/2+GAP)
def parse(sub):
    tk=re.findall(r'[MLC]|-?[\d.]+',sub); pts=[]; i=0; c=''
    while i<len(tk):
        if tk[i] in 'MLC': c=tk[i]; i+=1
        k=6 if c=='C' else 2; v=np.array(list(map(float,tk[i:i+k]))).reshape(-1,2); i+=k
        if c=='C':
            p0=pts[-1]; pts+=[(1-t)**3*p0+3*t*(1-t)**2*v[0]+3*t*t*(1-t)*v[1]+t**3*v[2] for t in np.linspace(0,1,41)[1:]]
        else: pts.append(v[0])
    return Polygon(pts).buffer(0)
def path(g): return ''.join('M'+'L'.join(f'{x:.4f} {y:.4f}' for x,y in list(r.coords)[:-1])+'Z' for p in getattr(g,'geoms',[g]) for r in[p.exterior,*p.interiors])
for n in('deskstrate-logo','deskstrate-logo-as-sent'):
    s=open(P+n+'.svg').read(); d=re.search(r' d="(.*?)"',s)[1]; subs=[q+'Z' for q in d.split('Z')[:-1]]; D=None; keep=''
    for q in subs:
        p=parse(q); x0,y0,x1,y1=p.bounds
        if x0>1.2 and x1>4 and x0<3: D=p
        elif x1>5: keep+=q
    x0,y0,x1,y1=D.bounds; y0=max(y0,0); cy=(y0+y1)/2; f=26/(26)
    top=D.intersection(box(0,0,9,cy)); D=unary_union([top,affinity.scale(top,1,-1,origin=(0,cy))]).buffer(1e-4).buffer(-1e-4)  # same curve top and bottom
    D=D.union(box(x0,y0,482*U,y1)); m,cut=mark(cy); D=D.difference(cut.intersection(box(0,0,483*U,9))).buffer(0)
    allm=[m,D]; new=path(D.simplify(.0005))+path(m.simplify(.0005))+keep
    s=s.replace(d,new); open(P+n+'.svg','w',newline='\n').write(s); open(P+n+'-white.svg','w',newline='\n').write(s.replace('#000','#fff'))
    ps=list(m.geoms)+list(getattr(D,'geoms',[D]))
    print(n,'line %.3f gap %.3f ring wall %.3f ring hole %.3f'%(W,GAP,42.5*U,70*U),'; smallest gap between parts %.3f'%min(a.distance(b) for i,a in enumerate(ps) for b in ps[:i]),len(ps),'x from',m.bounds[0])
