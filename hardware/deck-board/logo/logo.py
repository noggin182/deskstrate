import numpy as np
from shapely.geometry import box,Polygon
from shapely.ops import unary_union
S='C:/Users/noggin182/AppData/Local/Temp/claude/s/616478534963/scratchpad/'
k=2720/2576; a=np.fromfile(S+'logo.rgb',np.uint8).reshape(1530,2720,3)[:,:,0]>127
def polys(m):
    b=[]
    for j,row in enumerate(m):
        e=np.flatnonzero(np.diff(np.r_[0,row.astype(int),0])); b+=[box(s,j,t,j+1) for s,t in zip(e[::2],e[1::2])]
    return unary_union(b).simplify(.8)
orig=polys(a)
m=a.copy(); c0,c1=round(1737*k),round(1782*k)
seg=m[:,c0:c1]; print('constant part',all((seg[:,i]==seg[:,0]).mean()>.998 for i in range(c1-c0)))
m=np.concatenate([m[:,:c0],m[:,c1:]],1); sh=45
X=lambda x:round((x-sh)*k); m[round(812*k):round(900*k),X(2306):]=0
g=polys(m)
y=857*k; arrow=unary_union([box(X(2300),836.5*k,X(2358),877*k),Polygon([(X(2350),y-52*k),(X(2350),y+52*k),(X(2434),y)])])
g=g.union(arrow)
def path(g): return ''.join('M'+'L'.join(f'{x:.1f} {y:.1f}' for x,y in r.coords)+'Z' for p in getattr(g,'geoms',[g]) for r in [p.exterior,*p.interiors])
for n,q in(('given',orig),('tweak',g)):
    x0,y0,x1,y1=q.bounds; mm=26/(x1-x0); print(n,'ratio',(x1-x0)/(y1-y0),'height at 26mm',(y1-y0)*mm)
    for w in(.12,.15,.18,.2,.22,.25):
        r=w/2/mm; thin=q.difference(q.buffer(-r).buffer(r*1.15)); inv=q.buffer(r).buffer(-r*1.15).difference(q)
        big=lambda h:[(round(p.centroid.x/k),round(p.centroid.y/k),round(p.area*mm*mm,3)) for p in getattr(h,'geoms',[h]) if p.area*mm*mm>.006]
        print(w,'thin',len(big(thin)),big(thin)[:4],'gap',len(big(inv)),big(inv)[:5])
    open(S+n+'.path','w').write(f'{x0} {y0} {x1-x0} {y1-y0}\n'+path(q))
P={n:open(S+n+'.path').read().split('\n') for n in('given','tweak')}
def svg(n): return f'<svg viewBox="{P[n][0]}" style="width:100%"><path fill="#fff" fill-rule="evenodd" d="{P[n][1]}"/></svg>'
def fr(n):
    W,H=54.73,50.8; holes=[(2.54,2.54),(34.41,2.54),(52.19,2.54)]
    vb=list(map(float,P[n][0].split())); s=26/vb[2]; hh=vb[3]*s
    return f'<svg viewBox="0 38 {W} 13" style="width:100%"><path d="M0 0H{W}V{H-2.54}a2.54 2.54 0 0 1-2.54 2.54H2.54A2.54 2.54 0 0 1 0 {H-2.54}Z" fill="#101114"/><rect x="3.4" y="0" width="47.9" height="{H-6.275}" rx="2" fill="#f1f2f6"/>'+''.join(f'<circle cx="{x}" cy="{H-2.54}" r="1.35" fill="#f1f2f6"/>' for x,_ in holes)+f'<g transform="translate(5.6 {H-2.54-hh/2}) scale({s}) translate({-vb[0]} {-vb[1]})"><path fill="#fff" fill-rule="evenodd" d="{P[n][1]}"/></g></svg>'
open(S+'logo.html','w',encoding='utf8').write('<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Deskstrate logo</title><style>:root{color-scheme:light dark}body{margin:0;font:17px/1.5 system-ui,sans-serif;background:light-dark(#fff,#15161a);color:light-dark(#15161a,#f1f2f6)}main{max-width:900px;margin:auto;padding:24px 18px 60px}h1{font-size:30px;line-height:1.15;margin:0 0 18px}h2{font-size:20px;margin:30px 0 8px}.k{background:#101114;padding:26px 22px;border-radius:8px}.f{background:#f1f2f6;border-radius:8px;overflow:hidden}svg{display:block}</style></head><body><main><h1>Deskstrate logo</h1><h2>With both your changes</h2><div class="k">'+svg('tweak')+'</div><h2>As you sent it</h2><div class="k">'+svg('given')+'</div><h2>On the frame, 26 mm wide</h2><div class="f">'+fr('tweak')+'</div></main></body></html>')
