"""Trace Matt's logo picture into clean SVGs (cubic curves, filled, one colour): as sent, and with r/a closed up + arrow end."""
import numpy as np, math, sys
from shapely import contains_xy
from shapely.geometry import Polygon,box
from shapely.ops import unary_union
OUT='D:/Projects/deck-board/logo/'
k=2720/2576; gray=np.fromfile(sys.argv[1],np.uint8).reshape(1530,2720,3).mean(2)
def blur(a):
    for ax in(0,1):
        a=.25*np.roll(a,1,ax)+.5*a+.25*np.roll(a,-1,ax)
    return a
def contours(a,t=128):
    """marching squares, inside kept on one side so loops close"""
    b=a>t; H,W=a.shape; nxt={}; pos={}
    c=b[:-1,:-1]*1+b[:-1,1:]*2+b[1:,1:]*4+b[1:,:-1]*8
    # edges: 0 top,1 right,2 bottom,3 left ; direction with inside on the right
    tab={1:[(3,0)],2:[(0,1)],3:[(3,1)],4:[(1,2)],5:[(3,0),(1,2)],6:[(0,2)],7:[(3,2)],8:[(2,3)],9:[(2,0)],10:[(0,1),(2,3)],11:[(2,1)],12:[(1,3)],13:[(1,0)],14:[(0,3)]}
    def key(j,i,e): return {0:('h',j,i),1:('v',j,i+1),2:('h',j+1,i),3:('v',j,i)}[e]
    def pt(K):
        o,j,i=K; p=a[j,i]; q=a[j,i+1] if o=='h' else a[j+1,i]; f=(t-p)/(q-p); return (i+f+.5,j+.5) if o=='h' else (i+.5,j+f+.5)
    for j,i in zip(*np.nonzero((c>0)&(c<15))):
        for e0,e1 in tab[int(c[j,i])]: nxt[key(j,i,e0)]=key(j,i,e1)
    loops=[]
    while nxt:
        s=next(iter(nxt)); L=[]; K=s
        while K in nxt: L.append(pt(K)); K=nxt.pop(K)
        loops.append(np.array(L))
    return [l for l in loops if abs(Polygon(l).area)>60]
def resample(l,step=1.0):
    q=np.vstack([l,l[:1]]); d=np.r_[0,np.cumsum(np.hypot(*np.diff(q,axis=0).T))]; n=max(16,int(d[-1]/step)); s=np.linspace(0,d[-1],n,endpoint=False)
    return np.c_[np.interp(s,d,q[:,0]),np.interp(s,d,q[:,1])]
def corners(p,w=7,deg=38):
    u=p-np.roll(p,w,0); v=np.roll(p,-w,0)-p; an=np.abs(np.degrees(np.arctan2(u[:,0]*v[:,1]-u[:,1]*v[:,0],(u*v).sum(1))))
    n=len(p); return [i for i in range(n) if an[i]>deg and an[i]>=max(an[(i+j)%n] for j in range(-w,w+1)) and not(an[i]==an[(i-1)%n])]
def unit(v): return v/(np.linalg.norm(v)+1e-12)
def B(c,t):
    t=t[:,None]; return (1-t)**3*c[0]+3*t*(1-t)**2*c[1]+3*t*t*(1-t)*c[2]+t**3*c[3]
def fit(p,t1,t2,err,depth=0):
    L=np.linalg.norm(p[-1]-p[0])
    ln=unit(p[-1]-p[0]); off=np.abs((p-p[0])@np.array([-ln[1],ln[0]]))
    if off.max()<.25 and ln@t1>.995 and -ln@t2>.995: return [np.array([p[0],p[0],p[-1],p[-1]])]   # straight line
    if len(p)<4: return [np.array([p[0],p[0]+t1*L/3,p[-1]+t2*L/3,p[-1]])]
    d=np.r_[0,np.cumsum(np.hypot(*np.diff(p,axis=0).T))]; t=d/d[-1]
    for _ in range(6):
        b0,b1,b2,b3=(1-t)**3,3*t*(1-t)**2,3*t*t*(1-t),t**3
        A1=b1[:,None]*t1; A2=b2[:,None]*t2; r=p-((b0+b1)[:,None]*p[0]+(b2+b3)[:,None]*p[-1])
        C=np.array([[(A1*A1).sum(),(A1*A2).sum()],[(A1*A2).sum(),(A2*A2).sum()]]); x=np.array([(A1*r).sum(),(A2*r).sum()])
        try: a1,a2=np.linalg.solve(C,x)
        except np.linalg.LinAlgError: a1=a2=L/3
        if a1<L*.02 or a2<L*.02 or a1>3*d[-1] or a2>3*d[-1]: a1=a2=L/3
        c=np.array([p[0],p[0]+t1*a1,p[-1]+t2*a2,p[-1]]); q=B(c,t); e=np.hypot(*(q-p).T)
        if e.max()<err: return [c]
        d1=3*(B2(c[1:]-c[:-1],t)); d2=6*(B1(c[2:]-2*c[1:-1]+c[:-2],t)); num=((q-p)*d1).sum(1); den=(d1*d1).sum(1)+((q-p)*d2).sum(1)
        t=np.clip(np.where(np.abs(den)>1e-9,t-num/den,t),0,1); t=np.maximum.accumulate(t)
    m=int(np.clip(e.argmax(),2,len(p)-3)); w=min(max(4,len(p)//10),12,m,len(p)-1-m); tc=unit(p[m-w]-p[m+w])
    return fit(p[:m+1],t1,tc,err,depth+1)+fit(p[m:],-tc,t2,err,depth+1)
def B1(c,t): t=t[:,None]; return (1-t)*c[0]+t*c[1]
def B2(c,t): t=t[:,None]; return (1-t)**2*c[0]+2*t*(1-t)*c[1]+t*t*c[2]
def dp(p,i,j,tol,out):
    a,b=p[i],p[j]; n=unit(b-a); q=p[i:j+1]-a; off=np.abs(q@np.array([-n[1],n[0]])); m=int(off.argmax())
    if off[m]>tol and 0<m<j-i: dp(p,i,i+m,tol,out); dp(p,i+m,j,tol,out)
    else: out.append((i,j))
def curves(l,err=.8):
    p=resample(l); n=len(p); c=p.mean(0); r=np.hypot(*(p-c).T)
    if r.std()<.02*r.mean()+.2 and r.std()/r.mean()<.05:      # a round hole
        R=r.mean(); K=.5523*R; e=[np.array(v,float) for v in((1,0),(0,1),(-1,0),(0,-1))]
        return [np.array([c+R*e[i],c+R*e[i]+K*e[(i+1)%4],c+R*e[(i+1)%4]+K*e[i],c+R*e[(i+1)%4]]) for i in range(4)]
    # start at the farthest point, split into straight runs
    st=int(np.hypot(*(p-c).T).argmax()); p=np.roll(p,-st,0); q=np.vstack([p,p[:1]]); sg=[]; dp(q,0,n//2,.5,sg); dp(q,n//2,n,.5,sg)
    def ang(s): v=q[s[1]]-q[s[0]]; return math.degrees(math.atan2(v[1],v[0]))
    def turn(i,j): return abs((ang(sg[j%len(sg)])-ang(sg[i%len(sg)])+180)%360-180)
    lines=[]
    def bend(i,sg_):   # how far the outline turns within 14 px past this end
        d0=p[(i-sg_*2)%n]-p[(i-sg_*8)%n]; d1=p[(i+sg_*15)%n]-p[(i+sg_*9)%n]
        return abs((math.degrees(math.atan2(d1[1],d1[0])-math.atan2(d0[1],d0[0]))+180)%360-180)
    for i,(a_,b_) in enumerate(sg):
        L=np.linalg.norm(q[b_]-q[a_])
        if L>=34 or(L>=17 and max(bend(b_,1),bend(a_,-1))>32) or(L>=9 and bend(b_,1)>32 and bend(a_,-1)>32): lines.append([a_,b_])
    # two collinear neighbours are one line
    k2=[]
    for x in lines:
        if k2 and x[0]-k2[-1][1]<=2 and abs((ang(x)-ang(k2[-1])+180)%360-180)<2.5: k2[-1][1]=x[1]
        else: k2.append(x)
    if len(k2)>1 and k2[0][0]+n-k2[-1][1]<=2 and abs((ang(k2[0])-ang(k2[-1])+180)%360-180)<2.5: z=k2.pop(0); k2[-1][1]=z[1]+n
    geo=[]
    Pn=lambda i: p[i%n]
    for a_,b_ in k2:
        t=min(6,(b_-a_)//4); idx=np.arange(a_+t,b_-t+1)%n; pp=p[idx]; m=pp.mean(0); v=np.linalg.svd(pp-m)[2][0]
        if v@(Pn(b_)-Pn(a_))<0: v=-v
        an=math.degrees(math.atan2(v[1],v[0])); sn=round(an/45)*45
        if abs(an-sn)<1.6: v=np.array([math.cos(math.radians(sn)),math.sin(math.radians(sn))])
        geo.append((m,v,a_,b_))
    out=[]; N=len(geo); starts=[None]*N; ends=[None]*N; joint=[None]*N
    for i in range(N):
        m,v,a_,b_=geo[i]; m2,v2,a2,b2=geo[(i+1)%N]
        if i==N-1: a2+=n
        cr=v[0]*v2[1]-v[1]*v2[0]; X_=None
        if abs(cr)>.2:
            t=((m2-m)[0]*v2[1]-(m2-m)[1]*v2[0])/cr; X_=m+t*v
            if np.linalg.norm(X_-Pn(b_))>5 or np.linalg.norm(X_-Pn(a2))>5: X_=None
        if X_ is not None: ends[i]=X_; starts[(i+1)%N]=X_
        else:
            s1,s2=b_-2,a2+2; ends[i]=m+v*((Pn(s1)-m)@v); starts[(i+1)%N]=m2+v2*((Pn(s2)-m2)@v2); joint[i]=(s1,s2)
    for i in range(N):
        out.append(np.array([starts[i],starts[i],ends[i],ends[i]]))
        if joint[i]:
            s1,s2=joint[i]; w=p[np.arange(s1,s2+1)%n].copy(); w[0]=ends[i]; w[-1]=starts[(i+1)%N]
            out+=fit(w,geo[i][1],-geo[(i+1)%N][1],err)
    return out
def emit(gray,name,title):
    ls=contours(blur(gray)); cs=[curves(l) for l in ls]; pts=np.vstack([B(c,np.linspace(0,1,24)) for l in cs for c in l]); x0,y0=pts.min(0); x1,y1=pts.max(0); s=26/(x1-x0)
    f=lambda q: f'{(q[0]-x0)*s:.4f} {(q[1]-y0)*s:.4f}'; d=''
    for l in cs:
        d+='M'+f(l[0][0])
        for c in l: d+=('L'+f(c[3])) if (c[0]==c[1]).all() and (c[2]==c[3]).all() else 'C'+' '.join(f(q) for q in c[1:])
        d+='Z'
    h=(y1-y0)*s
    for suf,col in(('','#000'),('-white','#fff')):
        open(OUT+name+suf+'.svg','w',newline='\n').write(f'<svg xmlns="http://www.w3.org/2000/svg" width="26mm" height="{h:.3f}mm" viewBox="0 0 26 {h:.4f}"><title>{title}</title><path fill="{col}" fill-rule="evenodd" d="{d}"/></svg>\n')
    # check the curves against the picture
    g=None
    for l in cs:
        q=Polygon(np.vstack([B(c,np.linspace(0,1,24)) for c in l])).buffer(0); g=q if g is None else g.symmetric_difference(q)
    ref=None
    for l in ls: q=Polygon(l).buffer(0); ref=q if ref is None else ref.symmetric_difference(q)
    print(name,'26 x %.2f mm'%h,len(ls),'outlines',sum(map(len,cs)),'curves; area difference %.3f%%'%(100*g.symmetric_difference(ref).area/ref.area),'furthest %.2f px'%max(g.hausdorff_distance(ref),0))
emit(gray,'deskstrate-logo-as-sent','Deskstrate')
c0,c1=round(1737*k),round(1782*k); m=np.concatenate([gray[:,:c0],gray[:,c1:],np.repeat(gray[:,-1:],c1-c0,1)],1); sh=45
X=lambda x:(x-sh)*k; m[round(812*k):round(902*k),round(X(2304)):]=15
y=856.5*k; arrow=unary_union([box(X(2290),836*k,X(2358),877*k),Polygon([(X(2350),y-48*k),(X(2350),y+48*k),(X(2430),y)])])
yy,xx=np.mgrid[round(780*k):round(930*k),round(X(2280)):round(X(2450))]; cov=np.mean([contains_xy(arrow,xx+dx,yy+dy) for dx in(.125,.375,.625,.875) for dy in(.125,.375,.625,.875)],0)
sl=np.s_[round(780*k):round(930*k),round(X(2280)):round(X(2450))]; m[sl]=np.maximum(m[sl],15+cov*240)
emit(m,'deskstrate-logo','Deskstrate')
