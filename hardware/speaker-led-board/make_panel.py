"""Breakaway panel: 2 speaker boards + 1 sub board. Reuses make_board.py's finished gerbers, moved into place; writes panel/."""
import math,os,sys,re,csv,zipfile,io,contextlib
from shapely.geometry import Point,LineString,box
from shapely.ops import unary_union
from shapely import affinity
HERE=os.path.dirname(os.path.abspath(__file__)); D=os.path.join(HERE,'panel'); OUT=os.path.join(D,'gerbers'); os.makedirs(OUT,exist_ok=True)
SLOT=2; TAB=3.4; BITE=.5; BR=.35; RAIL=5; WEB=2; SIDE=3.2
src=open(os.path.join(HERE,'make_board.py'),encoding='utf8').read().split('# ---------- gerbers')[0]
def load(k):
    sys.argv=['x',k]; ns={'__file__':os.path.join(HERE,'make_board.py'),'__name__':'x'}
    with contextlib.redirect_stdout(io.StringIO()): exec(src,ns)
    return ns
B={k:load(k) for k in('speaker','sub')}
H=2*RAIL+2*(B['sub']['R']+SLOT); x=SIDE; inst=[]
for k in('speaker','speaker','sub'):
    r=B[k]['R']+SLOT; inst.append((k,x+r,H/2)); x+=2*r+WEB
W=x-WEB+SIDE
frame=box(0,0,W,H); tabs=[]; bites=[]; boards=[]
TA={'speaker':(60,120,240,300),'sub':(45,135,225,315)}
bad=[]
for k,cx,cy in inst:
    n=B[k]; R=n['R']; frame=frame.difference(Point(cx,cy).buffer(R+SLOT,128)); b=affinity.translate(n['board'],cx,cy); boards.append(b)
    for a in TA[k]:
        t=affinity.rotate(box(R-.3,-TAB/2,R+SLOT+.3,TAB/2),a,origin=(0,0)); tabs.append(affinity.translate(t,cx,cy))
        for j in(-1.5,-.5,.5,1.5):
            q=math.radians(a)+j*.85/(R+BR); h=((R+BR)*math.cos(q),(R+BR)*math.sin(q)); bites.append((cx+h[0],cy+h[1])); g=Point(h).buffer(BITE/2)
            d=min(min(c.distance(g) for c in n['cu'].values()),n['pour'].distance(g))
            if d<.2: bad.append(f'{k} bite to copper {d:.2f}')
            for p in n['parts']:
                if p.distance(g)<.5: bad.append(f'{k} bite {a} to part {p.distance(g):.2f}')
        for s in(1,-1):
            if t.distance(n['notch'](s))<1: bad.append('tab near notch')
panel=unary_union([frame,*boards,*tabs])
if panel.geom_type!='Polygon': bad.append('panel not one piece')
tool=[(3,2.5),(W-3,2.5),(3,H-2.5),(W-3,H-2.5)]; fid=[(8,3.85),(W-8,3.85),(8,H-3.85)]
for p in tool:
    if Point(p).buffer(1).distance(panel.exterior)<1 or any(Point(p).buffer(1).distance(LineString(i.coords))<1 for i in panel.interiors): bad.append('tooling hole')
for p in fid:
    if not panel.contains(Point(p).buffer(1)): bad.append(f'fiducial {p}')
f=lambda v:f'{round(v*1e6):d}'
NAME='speaker-sub-panel'
for ext in('GTL','GTS','GTP','GTO','GBL','GBS','GBO'):
    ap={}; body=[]; head=None; mac=False
    def use(d):
        ap.setdefault(d,10+len(ap)); return f'D{ap[d]}*'
    for k,cx,cy in inst:
        L=open(f'{HERE}/{k}/gerbers/{k}-led-board.{ext}').read().split('\n'); m={}; head=L[:4]
        for l in L[4:]:
            q=re.match(r'%ADD(\d+)(.*)\*%$',l)
            if l.startswith('%AM'): mac=True
            elif q: m[q[1]]=q[2]
            elif re.match(r'D\d\d+\*$',l): body.append(use(m[l[1:-1]]))
            elif (q:=re.match(r'X(-?\d+)Y(-?\d+)(D0\d\*)$',l)): body.append(f'X{int(q[1])+round(cx*1e6)}Y{int(q[2])+round(cy*1e6)}{q[3]}')
            elif l in('','M02*','%LPD*%') : body+=([l] if l=='%LPD*%' else [])
            elif l in('G36*','G37*','G01*','%LPC*%'): body.append(l)
            else: raise SystemExit('unknown gerber line '+l)
    if ext in('GTL','GTS'):
        body.append('%LPD*%'); body.append(use('C,1.0000' if ext=='GTL' else 'C,2.0000')); body+=[f'X{f(x)}Y{f(y)}D03*' for x,y in fid]
    h=head+(['%AMRR*21,1,$1,$2,0,0,$3*%'] if mac else [])+[f'%ADD{d}{a}*%' for a,d in ap.items()]
    open(f'{OUT}/{NAME}.{ext}','w',newline='\n').write('\n'.join(h+['%LPD*%']+body+['M02*'])+'\n')
o=['%FSLAX46Y46*%','%MOMM*%','%TF.FileFunction,Profile,NP*%','%TF.FilePolarity,Positive*%','%ADD10C,0.1000*%','%LPD*%','D10*','G01*']
for ring in[panel.exterior,*panel.interiors]:
    c=list(ring.simplify(.002).coords); o+=[f'X{f(x)}Y{f(y)}D0{1 if i else 2}*' for i,(x,y) in enumerate(c)]
open(f'{OUT}/{NAME}.GKO','w',newline='\n').write('\n'.join(o+['M02*'])+'\n')
pth={1:[],2:[]}
for k,cx,cy in inst:
    t=0
    for l in open(f'{HERE}/{k}/gerbers/{k}-led-board-PTH.DRL').read().split('%')[1].split('\n'):
        if re.match(r'T[12]$',l): t=int(l[1])
        elif (q:=re.match(r'X(.*)Y(.*)',l)): pth[t].append((float(q[1])+cx,float(q[2])+cy))
def drl(n,tools):
    open(f'{OUT}/{NAME}-{n}.DRL','w',newline='\n').write('M48\nMETRIC,TZ\nFMAT,2\n'+''.join(f'T{i}C{d:.3f}\n' for i,(d,_) in enumerate(tools,1))+'%\nG90\nG05\n'+''.join(f'T{i}\n'+''.join(f'X{x:.3f}Y{y:.3f}\n' for x,y in p) for i,(_,p) in enumerate(tools,1))+'T0\nM30\n')
drl('PTH',[(.3,pth[1]),(.5,pth[2])]); drl('NPTH',[(BITE,bites),(2.0,tool)])
led=cap=0; rows=[]; 
for k,cx,cy in inst:
    m={}
    for r in csv.DictReader(open(f'{HERE}/{k}/CPL.csv')):
        if r['Designator'][0]=='L': led+=1; n=f'LED{led}'
        else: cap+=1; n=f'C{cap}'
        rows.append([n,f"{float(r['Mid X'][:-2])+cx:.4f}mm",f"{float(r['Mid Y'][:-2])+cy:.4f}mm",'Top',r['Rotation']])
with open(D+'/CPL.csv','w',newline='') as o: c=csv.writer(o); c.writerow(['Designator','Mid X','Mid Y','Layer','Rotation']); c.writerows(rows)
with open(D+'/BOM.csv','w',newline='') as o:
    c=csv.writer(o); c.writerow(['Comment','Designator','Footprint','JLCPCB Part #'])
    c.writerow(['SK6805-EC20',','.join(f'LED{i+1}' for i in range(led)),'LED-SMD_4P-L2.0-W2.0','C2890036']); c.writerow(['100nF 16V X7R',','.join(f'C{i+1}' for i in range(cap)),'C0402','C1525'])
with zipfile.ZipFile(f'{D}/{NAME}-gerbers.zip','w',zipfile.ZIP_DEFLATED) as z:
    for n in sorted(os.listdir(OUT)): z.write(f'{OUT}/{n}',n)
print(f'panel {W:.1f} x {H:.1f} mm, {led} LEDs, {cap} caps, {len(panel.interiors)} slots; problems: {bad or "none"}')
