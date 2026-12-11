"""the finished logo as a shapely shape: logo(x,cy) puts its left edge at x and its middle at cy"""
import re,os,numpy as np
from shapely.geometry import Polygon
from shapely import affinity
def logo(x,cy):
    s=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'deskstrate-logo.svg')).read(); g=None
    for sub in re.search(r' d="(.*?)"',s)[1].split('Z')[:-1]:
        tk=re.findall(r'[MLC]|-?[\d.]+',sub); pts=[];i=0;c=''
        while i<len(tk):
            if tk[i] in 'MLC': c=tk[i];i+=1
            k=6 if c=='C' else 2; v=np.array(list(map(float,tk[i:i+k]))).reshape(-1,2); i+=k
            if c=='C':
                p0=pts[-1]; pts+=[(1-t)**3*p0+3*t*(1-t)**2*v[0]+3*t*t*(1-t)*v[1]+t**3*v[2] for t in np.linspace(0,1,17)[1:]]
            else: pts.append(v[0])
        p=Polygon(pts).buffer(0); g=p if g is None else g.symmetric_difference(p)
    x0,y0,x1,y1=g.bounds
    return affinity.translate(g.simplify(.003),x-x0,cy-(y0+y1)/2)
