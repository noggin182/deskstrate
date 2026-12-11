from make_deck import *
import zipfile,csv
items+=pickle.load(open(os.path.join(HERE,'routed.pkl'),'rb'))
problems=[]
for it in items:
    if it['k']=='via': drills.append((.3,*it['c'],1))
# ---- stitching vias
M,V=maps('GND',.2,items)
gnd=[]
for X in np.arange(1.6,T,3.1):
    for Y in np.arange(1.6,H,3.1):
        i,j=int(round(X/G)),int(round(Y/G))
        if V[i,j] or M[0][i,j] or M[1][i,j]: continue
        if any(it['net']=='GND' and it['k']!='via' and it['g'].distance(Point(X,Y))<.5 for it in items): continue
        if not(abs(X-23.3)<.06 and abs(Y-26.4)<.06): gnd.append((round(i*G,3),round(j*G,3)))
for x,y in gnd: items.append(dict(net='GND',L='TB',g=Point(x,y).buffer(.3,32),k='via',c=(x,y))); drills.append((.3,x,y,1))
# ---- ground pour
def pour_for(l):
    base=board.buffer(-.4)
    for g,c in keep: base=base.difference(g.buffer(c,16))
    base=base.difference(unary_union([it['g'].buffer(.25,8) for it in items if it['net']!='GND' and l in it['L']]))
    pads=[it for it in items if it['net']=='GND' and l in it['L'] and it['k'] in('th','smd')]
    a=base.difference(unary_union([it['g'].buffer(.25,8) for it in pads]))
    a=a.buffer(-.12).buffer(.12)
    sp=[]
    for it in pads:
        x0,y0,x1,y1=it['g'].bounds; cx,cy=(x0+x1)/2,(y0+y1)/2; e=.5; w=.2 if min(x1-x0,y1-y0)<.8 else .3
        for s in(box(cx-w,y0-e,cx+w,y1+e),box(x0-e,cy-w,x1+e,cy+w)):
            s=s.intersection(base.union(it['g']))
            s=unary_union([p for p in getattr(s,'geoms',[s]) if p.intersects(it['g'])]); sp.append(s)
    a=unary_union([a]+sp+[it['g'] for it in items if it['net']=='GND' and l in it['L']])
    return [p for p in getattr(a,'geoms',[a]) if p.area>.05]
for rnd_ in range(4):
    isl=[]
    pour={l:pour_for(l) for l in 'TB'}
    # join pieces through vias/holes; drop what touches nothing
    pcs=[(l,p) for l in 'TB' for p in pour[l]]
    par=list(range(len(pcs)))
    def F(i):
        while par[i]!=i: i=par[i]
        return i
    thr=[it for it in items if it['net']=='GND' and it['k'] in('via','th')]
    for it in thr:
        h=[i for i,(l,p) in enumerate(pcs) if p.intersects(it['g'])]
        for i in h[1:]: par[F(i)]=F(h[0])
    big=F(max(range(len(pcs)),key=lambda i:pcs[i][1].area))
    for i,(l,p) in enumerate(pcs):
        if F(i)!=big:
            hit=[it['c'] for it in items if it['net']=='GND' and l in it['L'] and it['k'] in('smd','th') and it['g'].intersects(p)]
            if hit: isl.append((l,p,hit))
    if not isl: break
    MM,VV=maps('GND',.2,items)
    for l,p,hit in isl:
        x0,y0,x1,y1=p.bounds; c=[(i,j) for i in range(int(x0/G)-8,int(x1/G)+9) for j in range(int(y0/G)-8,int(y1/G)+9) if 0<i<NX-1 and 0<j<NY-1 and not VV[i,j] and Point(i*G,j*G).distance(p)<.2]
        if not c: problems.append(f'GND island {l} {hit}'); continue
        i,j=min(c,key=lambda q:math.hypot(q[0]*G-hit[0][0],q[1]*G-hit[0][1])); x,y=round(i*G,3),round(j*G,3); print('extra GND via',x,y)
        items.append(dict(net='GND',L='TB',g=Point(x,y).buffer(.3,32),k='via',c=(x,y))); drills.append((.3,x,y,1))
pour={l:[p for i,(m,p) in enumerate(pcs) if m==l and F(i)==big] for l in 'TB'}
# a stitching via that only reaches a scrap of pour we dropped does nothing: take it out
dead=[q for q in gnd if not all(any(p.intersects(Point(q).buffer(.3)) for p in pour[l]) for l in 'TB')]
items[:]=[it for it in items if not(it['k']=='via' and it['net']=='GND' and it['c'] in dead)]
drills[:]=[d for d in drills if not(d[0]==.3 and (d[1],d[2]) in dead)]
gnd=[q for q in gnd if q not in dead]
if any(it['net']=='GND' and it['k']=='smd' and not any(p.contains(it['g'].buffer(-.01)) for p in pour['B']) for it in items): problems.append('GND pad not in pour')
# ---- independent checks on the finished copper
cop={l:[(it['net'],it['g']) for it in items if l in it['L'] and it['net']!='GND']+[('GND',p) for p in pour[l]] for l in 'TB'}
mn=9
for l in 'TB':
    gs=[g for _,g in cop[l]]; t=shapely.STRtree(gs)
    for i,(n,g) in enumerate(cop[l]):
        for j in t.query(g.buffer(.25)):
            if j>i and cop[l][j][0]!=n:
                d=g.distance(gs[j])
                if d<mn: mn=d; mw=(l,n,cop[l][j][0],d)
                if d<.15: problems.append(f'gap {l} {n}/{cop[l][j][0]} {d:.3f} at {g.centroid.x:.1f},{g.centroid.y:.1f}')
        d=g.distance(board.exterior)
        if d<.299 or not board.contains(g): problems.append(f'edge {n} {d:.2f}')
        for x in cutouts:
            if g.distance(x)<.2: problems.append(f'cutout {n}')
        for dd,x,y,p in drills:
            if not p and g.distance(Point(x,y).buffer(dd/2))<.19: problems.append(f'hole {n} {x:.1f},{y:.1f}')
# nets: rebuild connectivity from geometry alone
node=[(l,n,g) for l in 'TB' for n,g in cop[l]]; pr=list(range(len(node)))
def R(i):
    while pr[i]!=i: i=pr[i]
    return i
for l in 'TB':
    ix=[i for i,a in enumerate(node) if a[0]==l]; t=shapely.STRtree([node[i][2] for i in ix])
    for a,i in enumerate(ix):
        for b in t.query(node[i][2],'intersects'): pr[R(ix[b])]=R(i)
plated=[(x,y,d) for d,x,y,p in drills if p]+[((a+c)/2,(b+d)/2,w) for w,a,b,c,d in slots]
for x,y,d in plated:
    q=Point(x,y).buffer(d/2+.05); h=[i for i,a in enumerate(node) if a[2].intersects(q)]
    if {node[i][0] for i in h}!={'T','B'}: problems.append(f'barrel {x},{y} not on both sides')
    for i in h[1:]: pr[R(i)]=R(h[0])
comp={}
for i,a in enumerate(node): comp.setdefault(a[1],set()).add(R(i))
split={n:len(c) for n,c in comp.items() if len(c)>1 and n[0]!='u'}; 
roots={}
for n,c in comp.items():
    for r in c: roots.setdefault(r,set()).add(n)
short=[v for v in roots.values() if len(v)>1]
if split: problems.append(f'open nets {split}')
if short: problems.append(f'shorts {short}')
for i,(d1,x1,y1,p1) in enumerate(drills):
    for d2,x2,y2,p2 in drills[:i]:
        if math.hypot(x1-x2,y1-y2)-(d1+d2)/2<.25: problems.append(f'drills {x1:.1f},{y1:.1f} {x2:.1f},{y2:.1f}')
# ---- silkscreen
FONT={'B':[[(0,0),(0,1.4),(.7,1.4),(.95,1.2),(.95,.95),(.7,.75),(0,.75)],[(.7,.75),(1,.5),(1,.2),(.75,0),(0,0)]],'0':[[(.3,0),(0,.3),(0,1.1),(.3,1.4),(.7,1.4),(1,1.1),(1,.3),(.7,0),(.3,0)]],'1':[[(.2,1.1),(.5,1.4),(.5,0)]],'3':[[(0,1.4),(1,1.4),(.45,.85),(.8,.85),(1,.6),(1,.2),(.7,0),(0,0)]],'4':[[(.75,0),(.75,1.4),(0,.45),(1,.45)]],'5':[[(1,1.4),(0,1.4),(0,.8),(.7,.8),(1,.6),(1,.2),(.7,0),(0,0)]],'6':[[(.9,1.4),(.4,1.4),(0,.9),(0,.2),(.3,0),(.7,0),(1,.2),(1,.6),(.7,.8),(0,.8)]],'7':[[(0,1.4),(1,1.4),(.35,0)]],'9':[[(.1,0),(.6,0),(1,.5),(1,1.2),(.7,1.4),(.3,1.4),(0,1.2),(0,.8),(.3,.6),(1,.6)]],'8':[[(.3,.75),(0,1),(0,1.2),(.3,1.4),(.7,1.4),(1,1.2),(1,1),(.7,.75),(.3,.75),(0,.5),(0,.2),(.3,0),(.7,0),(1,.2),(1,.5),(.7,.75)]],'2':[[(0,1.1),(.3,1.4),(.7,1.4),(1,1.1),(1,.9),(0,0),(1,0)]],'A':[[(0,0),(.5,1.4),(1,0)],[(.2,.5),(.8,.5)]],'C':[[(1,1.1),(.7,1.4),(.3,1.4),(0,1.1),(0,.3),(.3,0),(.7,0),(1,.3)]],'D':[[(0,0),(0,1.4),(.6,1.4),(1,1),(1,.4),(.6,0),(0,0)]],'E':[[(1,1.4),(0,1.4),(0,0),(1,0)],[(0,.75),(.8,.75)]],'F':[[(1,1.4),(0,1.4),(0,0)],[(0,.75),(.8,.75)]],'G':[[(1,1.1),(.7,1.4),(.3,1.4),(0,1.1),(0,.3),(.3,0),(.7,0),(1,.3),(1,.7),(.6,.7)]],'H':[[(0,0),(0,1.4)],[(1,0),(1,1.4)],[(0,.7),(1,.7)]],'I':[[(.5,0),(.5,1.4)]],'J':[[(1,1.4),(1,.3),(.7,0),(.3,0),(0,.3)]],'K':[[(0,0),(0,1.4)],[(1,1.4),(0,.6)],[(.35,.85),(1,0)]],'L':[[(0,1.4),(0,0),(1,0)]],'N':[[(0,0),(0,1.4),(1,0),(1,1.4)]],'O':[[(.3,0),(0,.3),(0,1.1),(.3,1.4),(.7,1.4),(1,1.1),(1,.3),(.7,0),(.3,0)]],'Q':[[(.3,0),(0,.3),(0,1.1),(.3,1.4),(.7,1.4),(1,1.1),(1,.3),(.7,0),(.3,0)],[(.6,.4),(1,0)]],'R':[[(0,0),(0,1.4),(.7,1.4),(1,1.2),(1,.9),(.7,.7),(0,.7)],[(.5,.7),(1,0)]],'S':[[(1,1.2),(.7,1.4),(.3,1.4),(0,1.15),(0,.95),(.3,.75),(.7,.65),(1,.45),(1,.2),(.7,0),(.3,0),(0,.2)]],'T':[[(0,1.4),(1,1.4)],[(.5,1.4),(.5,0)]],'U':[[(0,1.4),(0,.3),(.3,0),(.7,0),(1,.3),(1,1.4)]],'V':[[(0,1.4),(.5,0),(1,1.4)]],'Y':[[(0,1.4),(.5,.7),(1,1.4)],[(.5,.7),(.5,0)]],'+':[[(0,.7),(1,.7)],[(.5,.2),(.5,1.2)]],'-':[[(0,.7),(1,.7)]],' ':[],'.':[[(.5,0),(.5,.1)]]}
def text(l,s,x,y,k=.75,a='l'):   # x,y = left/centre, vertical middle; bottom x given as seen from underneath
    w=(len(s)*1.4-.4)*k; x0=x-(w/2 if a=='c' else 0)
    for i,ch in enumerate(s):
        for st in FONT[ch]:
            pts=[(x0+(i*1.4+px)*k,y-(py-.7)*k) for px,py in st]
            silk[l].append(('L',.15,[(u(a_),b) for a_,b in pts] if l=='B' else pts))
def line_s(l,pts): silk[l].append(('L',.15,[(u(a_),b) for a_,b in pts] if l=='B' else pts))
if 1:
    text('T','3V',11.43,2.1,.75,'c'); text('T','GND',11.43,48.9,.75,'c'); text('T','5V',23.0,11.43)
    for k,(x,y,n) in KN.items(): text('T',n,x,y+7.6,.8,'c')
    text('B','5V IN',51.5,11,.65); text('B','RST',30.2,19.6,.65)
    text('B','USB SERIAL',28.4,22,.65,'c')
    text('B','U1',27.5,11.72,.6,'c'); text('B','U2',48.6,46.3,.65); text('B','U3',32.8,1.55,.65,'c'); text('B','Q1',26.4-1.56,15.9,.65)
    line_s('B',[(QX+3.1-.5,11.25),(QX+3.1+.1,11.25)])
    text('B','KEY LEDS',47.2,41.2,.6,'c')
    line_s('B',[(45.9,4.75),(47.5,4.75)]); line_s('B',[(46.7,3.95),(46.7,4.75)])
    # proto pads: a bar between neighbours that are joined, both sides
    def bar(x1,y1,x2,y2):
        b=LineString([(x1,y1),(x2,y2)]).buffer(.45,cap_style=2).difference(unary_union([Point(q).buffer(.85,64) for q in((x1,y1),(x2,y2))]))   # right up to the solder mask opening
        for l in 'TB': silk[l].append(('P',0,b))
    for y in ys: bar(1.27,y,3.81,y)
    for y in ys[4:]: bar(19.05,y,21.59,y)
    for k in range(4): bar(6.35+2.54*k,3.81,8.89+2.54*k,3.81); bar(6.35+2.54*k,46.99,8.89+2.54*k,46.99)
    for x in(1.27,3.81): bar(x,ys[1],x,ys[2])
    for a_,b_ in((1,2),(2,3)): bar(21.59,ys[a_],21.59,ys[b_])
    text('B','DOUT',52.2,ys[0]); text('T','DOUT',22.9,ys[0])
    text('B','3V',T-11.43,2.1,.75,'c'); text('B','GND',T-11.43,48.9,.75,'c')
    sys.path.insert(0,os.path.join(HERE,'logo')); from shape import logo
    lg=logo(UX-13,26.05); lg=affinity.affine_transform(lg,[-1,0,0,1,T,0])   # mirrored: it's read from underneath
    silk['B'].append(('P',0,lg))
    for x,cy in led:  # LED: mark the GND corner
        line_s('B',[(u(x-2.9),cy-1.6),(u(x-2.2),cy-1.6)])
allmask={l:unary_union(mask[l]) for l in 'TB'}; hole=unary_union([Point(x,y).buffer(d/2) for d,x,y,p in drills if d>.5]+cutouts)
for l in 'TB':
    for kind,w,p in silk[l]:
        bar_=kind=='P' and p.area<2; g=p if kind=='P' else LineString(p).buffer(w/2); p=p if kind=='L' else list(p.centroid.coords)
        if (g.intersection(allmask[l]).area>.002 if bar_ else g.distance(allmask[l])<.08) or g.distance(hole)<.1 or g.distance(board.exterior)<.2: problems.append(f'silk {l} over pad/hole at {p[0][0]:.1f},{p[0][1]:.1f} (under x {u(p[0][0]):.1f})')
print('smallest copper gap %.3f'%mn,mw,'GND vias',len(gnd),'all vias',sum(i['k']=='via' for i in items)); print('PROBLEMS:',*(problems or ['none']),sep='\n  ')
pickle.dump(dict(items=items,pour=pour,drills=drills,slots=slots,cutouts=cutouts,mask=mask,silk=silk,cut=CUT,parts=parts),open(os.path.join(HERE,'deck.pkl'),'wb'))
