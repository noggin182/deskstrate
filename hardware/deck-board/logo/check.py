import re,numpy as np
from shapely.geometry import Polygon
s=open('D:/Projects/deck-board/logo/deskstrate-logo.svg').read(); d=re.search(r' d="(.*?)"',s)[1]; g=None
for sub in d.split('Z')[:-1]:
    tk=re.findall(r'[MLC]|-?[\d.]+',sub); pts=[];i=0;c=''
    while i<len(tk):
        if tk[i] in 'MLC': c=tk[i];i+=1
        k=6 if c=='C' else 2; v=np.array(list(map(float,tk[i:i+k]))).reshape(-1,2); i+=k
        if c=='C':
            p0=pts[-1]; pts+=[(1-t)**3*p0+3*t*(1-t)**2*v[0]+3*t*t*(1-t)*v[1]+t**3*v[2] for t in np.linspace(0,1,33)[1:]]
        else: pts.append(v[0])
    p=Polygon(pts).buffer(0); g=p if g is None else g.symmetric_difference(p)
ps=sorted(g.geoms,key=lambda p:p.bounds[0])
for i,p in enumerate(ps): print(i,[round(v,2) for v in p.bounds],'holes',[[round(v,2) for v in Polygon(h).bounds] for h in p.interiors])
for i,a in enumerate(ps):
    for j in range(i):
        x=a.distance(ps[j])
        if x<.5: print('gap',j,i,round(x,3))
pl=lambda q:[x for x in getattr(q,'geoms',[q]) if x.area>.001]
seen=[]
for w in np.arange(.1,.5,.01):
    thin=pl(g.difference(g.buffer(-w/2,64).buffer(w/2*1.02,64)))
    # narrow spaces: closing
    nar=pl(g.buffer(w/2,64).buffer(-w/2*1.02,64).difference(g))
    for kind,l in(('thin',thin),('space',nar)):
        for q in l:
            c=(kind,round(q.centroid.x,1),round(q.centroid.y,1))
            if not any(c[0]==o[0] and abs(c[1]-o[1])<.25 and abs(c[2]-o[2])<.25 for o in seen): seen.append(c); print('%.2f'%w,c,round(q.area,4))
