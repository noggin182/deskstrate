"""Speaker and sub LED boards: SK6805-EC20 round the edge (speaker 6, sub 8) plus one in the middle. Run with: speaker | sub. Writes JLCPCB gerbers, drill, BOM, CPL and a 1:1 PDF,
and checks clearances first. LED side = top, wire side = bottom. mm, y up, origin at board centre."""
import math, os, sys, csv, zipfile
from shapely.geometry import Point, LineString, Polygon, box
from shapely.ops import unary_union
from shapely import affinity
KIND=sys.argv[1] if len(sys.argv)>1 else 'speaker'
# All mm. NX = centre of the notch's round inner end; the notch is open from there to the rim, so it
# takes a peg anywhere further out. PEG = range of peg centre radius to clear, PEGD = peg diameter.
V={'speaker':dict(LEDS=[-30,-90,-150,150,90,30],ROT=0,BP=[(2,.9)],DM=(1.9,-.3),S5=105,R=7.4,NX=5.79,NW=1.2,RL=6.0,RING=3.5,D3R=4.1,CAPS=[150,180,-120,-60,-90],C5V=3.48,CGND=2.64,VT=.8,DO=(3.5,.5),DV=(3.5,-1.3),PEG=(5.75,6.05),PEGD=1.9),
   # The sub has four spokes on the diagonals, pegs at top and bottom and the slot at bottom right (seen from the front).
   # It's drawn turned a quarter turn so the pegs are left and right here; on the LED side that puts the slot at 135 degrees.
   'sub':dict(LEDS=[-22.5,-67.5,-112.5,-157.5,157.5,112.5,67.5,22.5],ROT=45,BP=[(.6,1.6)],DM=(2,.1),S5=147,R=9.5,NX=7.7,NW=1.3,RL=8.0,RING=5.3,D3R=5.9,CAPS=[45,90,-45,-90,-135],C5V=5.30,CGND=6.14,VT=.8,DO=(5.2,.5),DV=(4.5,-1.2),PEG=(7.65,8.35),PEGD=2.0)}[KIND]
NAME=f'{KIND}-led-board'
HERE=os.path.join(os.path.dirname(os.path.abspath(__file__)),KIND); os.makedirs(HERE,exist_ok=True); OUT=os.path.join(HERE,'gerbers'); os.makedirs(OUT,exist_ok=True)
R,NX,NW=V['R'],V['NX'],V['NW']               # board radius, notch centre, notch half width
RL,RING=V['RL'],V['RING']                    # LED radius, 5V ring radius
LEDS=V['LEDS']; N=len(LEDS); DL=f'D{N}'      # chain order, clockwise seen from the LED side
CAPS=V['CAPS']; RC=(V['C5V']+V['CGND'])/2; SP=-(RL-RING+.02)
# wire holes: an exact 2.0 mm square. They sit over the slot above the disc's centre hole (slot about 3.3 mm wide, up to 4.4 mm from centre)
def turn(x,y):                      # turn the middle LED and wire holes to face the slot
    a=math.radians(V['ROT']); return (x*math.cos(a)-y*math.sin(a),x*math.sin(a)+y*math.cos(a))
HOLES={n:turn(*p) for n,p in {'5V':(-1,3.75),'GND':(1,3.75),'DOUT':(-1,1.75),'DIN':(1,1.75)}.items()}
PADD,HOLED,VIA,DRL=1.1,.5,.6,.3
rad=math.radians
def pol(r,a): return (r*math.cos(rad(a)),r*math.sin(rad(a)))
def loc(th,x,y):                   # LED frame: x clockwise, y outward
    c,s=math.cos(rad(th)),math.sin(rad(th)); return ((RL+y)*c+x*s,(RL+y)*s-x*c)
NX1,NW1=(1.28,.2) if KIND=='speaker' else (1.25,.15)  # trace squeezing past a notch: offset, width
TOPY=4.65 if KIND=='speaker' else 0  # the speaker's 5V ring steps out round the wire holes
traces=[];pads=[];vias=[];btr=[]          # traces (net,w,pts), pads (net,x,y,w,h,rot,part)
PIN={'GND':(-.65,.65),'DIN':(-.65,-.65),'5V':(.65,-.65),'DOUT':(.65,.65)}
def net(i,p): return {'GND':'GND','5V':'5V','DIN':'DIN' if i==0 else f'D{i}','DOUT':DL if i==N-1 else f'D{i+1}'}[p]
for i,th in enumerate(LEDS):
    for p,(x,y) in PIN.items(): pads.append((net(i,p),*loc(th,x,y),.7,.7,th-90,f'LED{i+1}'))
    g=loc(th,-1.4,.55 if KIND=='speaker' else .65); vias.append(('GND',*g)); traces.append(('GND',.3,[loc(th,-.65,.65),g]))
    traces.append(('5V',.3,[loc(th,.65,-.65),(.65,TOPY) if th==90 and TOPY else loc(th,.65,SP)]))
def arc(r,a0,a1,n=48): return [pol(r,a0+(a1-a0)*k/n) for k in range(n+1)]
def ang(p): return math.degrees(math.atan2(p[1],p[0]))
a0=ang(loc(LEDS[0],.65,SP)); a1=ang(loc(LEDS[-1],.65,SP))-360
if TOPY:
    ring=arc(RING,a0,125-360,100)+[(-2,4.1),(-1.45,TOPY),(1.45,TOPY),(2,4.1)]+arc(RING,55-360,a1,30)
    traces.append(('5V',.3,[HOLES['5V'],(-1,TOPY)]))
else:
    ring=arc(RING,a0,a1,120); traces.append(('5V',.4,[HOLES['5V'],pol(RING,V['S5'])]))
traces.append(('5V',.4 if not TOPY else .3,ring))
# middle LED, last in the chain, turned 90 degrees: GND bottom left, DIN bottom right, 5V top right, DOUT top left
for n,x,y in (('GND',-.65,-.65),(DL,.65,-.65),('5V',.65,.65),('DOUT',-.65,.65)): pads.append((n,*turn(x,y),.7,.7,90+V['ROT'],f'LED{N+1}'))
vias.append(('GND',*turn(-1.45,-.65))); traces.append(('GND',.3,[turn(-.65,-.65),turn(-1.45,-.65)]))
traces.append(('5V',.3,[turn(.65,.65),pol(RING,22+V['ROT'])]))
traces.append(('DOUT',.2,[turn(-.65,.65),HOLES['DOUT']]))
vias.append(('DIN',*V['DV'])); btr.append(('DIN',.25,[HOLES['DIN'],*V['BP'],V['DV']]))
for i in range(N-1):
    t,u=LEDS[i],LEDS[i+1]; n=f'D{i+1}'
    if i==N//2-1:                       # past the left notch
        q=loc(t,NX1,-1.75); v=loc(u,-.65,-1.7); r=V['D3R']
        b0,b1=ang(q),ang(v); b0+=360 if b0<0 else 0
        traces.append((n,NW1,[loc(t,.65,.65),loc(t,NX1,.45),q]+[pol(r,b0+(b1-b0)*k/30) for k in range(31)]+[v,loc(u,-.65,-.65)]))
    else: traces.append((n,.2,[loc(t,.65,.65),loc(t,1.6,.65),loc(u,-1.6,-.65),loc(u,-.65,-.65)]))
traces.append(('DIN',.2,[V['DV'],loc(LEDS[0],-.65,-.65)]))
t=LEDS[-1]; traces.append((DL,NW1,[loc(t,.65,.65),loc(t,NX1,.45),loc(t,NX1,-1.75),V['DO'],V['DM'],turn(.65,-.65)]))
for k,a in enumerate(CAPS):
    pads.append(('5V',*pol(V['C5V'],a),.5,.54,a,f'C{k+1}')); pads.append(('GND',*pol(V['CGND'],a),.5,.54,a,f'C{k+1}'))
    p=pol(V['CGND'],a); g=(p[0]-V['VT']*math.sin(rad(a)),p[1]+V['VT']*math.cos(rad(a))); vias.append(('GND',*g)); traces.append(('GND',.3,[pol(V['CGND'],a),g]))
# ---------- geometry check
sq=math.sqrt(R*R-NW*NW)
notch=lambda s: unary_union([Point(s*NX,0).buffer(NW,64),box(min(s*NX,s*(R+1)),-NW,max(s*NX,s*(R+1)),NW)])
board=Point(0,0).buffer(R,256).difference(notch(1)).difference(notch(-1))
def rect(x,y,w,h,a): return affinity.translate(affinity.rotate(box(-w/2,-h/2,w/2,h/2),a,origin=(0,0)),x,y)
cu={}
def add(n,g): cu.setdefault(n,[]).append(g)
for n,w,p in traces: add(n,LineString(p).buffer(w/2))
for n,x,y,w,h,a,_ in pads: add(n,rect(x,y,w,h,a))
for n,x,y in vias: add(n,Point(x,y).buffer(VIA/2))
for n,(x,y) in HOLES.items(): add(n,Point(x,y).buffer(PADD/2))
cu={n:unary_union(g) for n,g in cu.items()}
bad=[];names=sorted(cu);mins=9;pair=''
for i,n in enumerate(names):
    d=cu[n].distance(board.exterior)
    if d<.3 or not board.contains(cu[n]): bad.append(f'{n} to board edge {d:.3f}')
    for m in names[i+1:]:
        s=cu[n].distance(cu[m])
        if s<mins: mins,pair=s,f'{n}/{m}'
        if s<.15: bad.append(f'{n}/{m} gap {s:.3f}')
edge=min(g.distance(board.exterior) for g in cu.values())
for n in names:                    # every top net except GND is one piece; GND joins on the bottom
    k=1 if cu[n].geom_type=='Polygon' else len(cu[n].geoms)
    if n not in ('GND','DIN') and k!=1: bad.append(f'{n} is in {k} pieces')
for i,th in enumerate(LEDS):
    b=rect(*loc(th,0,0),2,2,th-90)
    for s in (1,-1):
        for pr in V['PEG']:
            if b.distance(Point(s*pr,0).buffer(V['PEGD']/2))<.3: bad.append(f'LED{i+1} body near peg')
for pr in V['PEG']:
    g=board.distance(Point(pr,0).buffer(V['PEGD']/2)); print(f'peg at radius {pr}: {g:.2f} mm clear of the board')
    if g<.2: bad.append('peg hits notch')
parts=[rect(0,0,2.2,2.2,V['ROT'])]+[rect(*loc(t,0,0),2.2,2.2,t-90) for t in LEDS]+[rect(*pol(RC,a),1.6,.8,a) for a in CAPS]
for i in range(len(parts)):
    for j in range(i): 
        if parts[i].distance(parts[j])<.25: bad.append(f'parts {i},{j} too close')
for n,x,y in vias:
    for m,(hx,hy) in HOLES.items():
        if math.hypot(x-hx,y-hy)-DRL/2-HOLED/2<.45: bad.append('drills too close')
clear=.25
pour=board.buffer(-.4)
for n,(x,y) in HOLES.items(): pour=pour.difference(Point(x,y).buffer(PADD/2+clear))
for n,w,p in btr: pour=pour.difference(LineString(p).buffer(w/2+clear)).difference(Point(p[-1]).buffer(VIA/2+clear))
if pour.geom_type!='Polygon': pour=max(pour.geoms,key=lambda g:g.area)
for k in [V['ROT']+j for j in (0,45,90)]: pour=pour.union(LineString([HOLES['GND'],(HOLES['GND'][0]+1.1*math.cos(rad(k)),HOLES['GND'][1]+1.1*math.sin(rad(k)))]).buffer(.2))
pour=pour.union(Point(*HOLES['GND']).buffer(PADD/2))
if pour.geom_type!='Polygon': bad.append('ground pour is split')
for n,x,y in vias:
    if n=='GND' and not pour.contains(Point(x,y).buffer(VIA/2)): bad.append(f'via outside ground pour {x:.2f},{y:.2f}')
for m,(hx,hy) in HOLES.items():
    if m!='GND' and pour.distance(Point(hx,hy).buffer(PADD/2))<.19: bad.append(f'pour to {m}')
lb=min(rect(*loc(t,0,0),2,2,t-90).distance(board.exterior) for t in LEDS); print(f'LED body to edge {lb:.2f}, caps {min(p.distance(board.exterior) for p in parts[1+N:]):.2f}')
print(KIND,f'smallest gap {mins:.3f} mm ({pair}); copper to edge {edge:.3f} mm; LEDs to peg ok; problems: {bad or "none"}')
if bad: raise SystemExit(1)
# ---------- gerbers
f=lambda v: f'{round(v*1e6):d}'
class G:
    def __init__(s,func,pol='Positive'):
        s.h=['%FSLAX46Y46*%','%MOMM*%',f'%TF.FileFunction,{func}*%',f'%TF.FilePolarity,{pol}*%'];s.ap={};s.b=[];s.mac=False
    def use(s,k):
        if k not in s.ap: s.ap[k]=10+len(s.ap)
        s.b.append(f'D{s.ap[k]}*')
    def flash(s,k,x,y): s.use(k); s.b.append(f'X{f(x)}Y{f(y)}D03*')
    def line(s,w,p):
        s.use(('C',w)); s.b.append('G01*'); s.b.append(f'X{f(p[0][0])}Y{f(p[0][1])}D02*')
        s.b+= [f'X{f(x)}Y{f(y)}D01*' for x,y in p[1:]]
    def region(s,c):
        c=list(c); s.b+=['G36*','G01*',f'X{f(c[0][0])}Y{f(c[0][1])}D02*']+[f'X{f(x)}Y{f(y)}D01*' for x,y in c[1:]]+['G37*']
    def save(s,name):
        L=s.h[:]
        if any(k[0]=='R' for k in s.ap): L.append('%AMRR*21,1,$1,$2,0,0,$3*%')
        for k,d in s.ap.items(): L.append(f'%ADD{d}C,{k[1]:.4f}*%' if k[0]=='C' else f'%ADD{d}RR,{k[1]:.4f}X{k[2]:.4f}X{k[3]:.2f}*%')
        open(os.path.join(OUT,name),'w',newline='\n').write('\n'.join(L+['%LPD*%']+s.b+['M02*'])+'\n')
top=G('Copper,L1,Top');tm=G('Soldermask,Top','Negative');tp=G('Paste,Top');bot=G('Copper,L2,Bot');bm=G('Soldermask,Bot','Negative');ts=G('Legend,Top');bs=G('Legend,Bot');ed=G('Profile,NP')
for n,w,p in traces: top.line(w,p)
for n,x,y,w,h,a,_ in pads:
    a=a%180; top.flash(('R',w,h,a),x,y); tm.flash(('R',w+.1,h+.1,a),x,y); tp.flash(('R',w,h,a),x,y)
for n,x,y in vias: top.flash(('C',VIA),x,y); bot.flash(('C',VIA),x,y)
for n,(x,y) in HOLES.items():
    for q in (top,bot): q.flash(('C',PADD),x,y)
    for q in (tm,bm): q.flash(('C',PADD+.1),x,y)
bot.region(pour.exterior.coords)
if pour.interiors:
    bot.b.append('%LPC*%')
    for h in pour.interiors: bot.region(h.coords)
    bot.b.append('%LPD*%')
    for n,x,y in vias: bot.flash(('C',VIA),x,y)
    for n,(x,y) in HOLES.items(): bot.flash(('C',PADD),x,y)
for n,w,p in btr: bot.line(w,p)
# outline with true arcs
P=lambda x,y,i=None,j=None,d=1: f'X{f(x)}Y{f(y)}'+('' if i is None else f'I{f(i)}J{f(j)}')+f'D0{d}*'
ed.use(('C',.1)); ed.b+=['G75*','G01*',P(sq,NW,d=2),P(NX,NW),'G03*',P(NX,-NW,0,-NW),'G01*',P(sq,-NW),'G02*',P(-sq,-NW,-sq,NW),'G01*',P(-NX,-NW),'G03*',P(-NX,NW,0,NW),'G01*',P(-sq,NW),'G02*',P(sq,NW,sq,-NW)]
# silkscreen stroke letters on a 0..1 by 0..1.4 grid
FONT={'5':[[(1,1.4),(0,1.4),(0,.8),(.7,.8),(1,.6),(1,.2),(.7,0),(0,0)]],'V':[[(0,1.4),(.5,0),(1,1.4)]],'D':[[(0,0),(0,1.4),(.6,1.4),(1,1),(1,.4),(.6,0),(0,0)]],'O':[[(.3,0),(0,.3),(0,1.1),(.3,1.4),(.7,1.4),(1,1.1),(1,.3),(.7,0),(.3,0)]],'U':[[(0,1.4),(0,.3),(.3,0),(.7,0),(1,.3),(1,1.4)]],'T':[[(0,1.4),(1,1.4)],[(.5,1.4),(.5,0)]],'G':[[(1,1.1),(.7,1.4),(.3,1.4),(0,1.1),(0,.3),(.3,0),(.7,0),(1,.3),(1,.7),(.6,.7)]],'N':[[(0,0),(0,1.4),(1,0),(1,1.4)]],'I':[[(.5,0),(.5,1.4)]],'1':[[(.2,1.1),(.5,1.4),(.5,0)]]}
TXT=[]
def text(g,s,cx,cy,k,mir=False,rot=False,flip=1):   # flip=-1 turns the word half a turn where it is
    w=len(s)*1.4-.4; T=turn if rot else (lambda x,y:(x,y))
    for n,ch in enumerate(s):
        for st in FONT[ch]:
            q=[T(cx+flip*(-1 if mir else 1)*(x+n*1.4-w/2)*k,cy+flip*(y-.7)*k) for x,y in st]; g.line(.15,q)
            if g is bs: TXT.append(LineString(q).buffer(.075))
for n,x,y in (('5V',-2.6,3.75),('DOUT',-3.45,1.75),('GND',3.05,3.75),('DIN',3.05,1.75)): text(bs,n,x,y,.62,True,True,1 if KIND=='speaker' else -1)  # on the wire holes' axis
text(ts,'1',*pol(4.2,-52 if KIND=='speaker' else -33),.55)
if True:    # outline of the diffuser's keyhole hole (Matt's calipers, same on speaker and sub), broken round anything with bare copper
    KD,KH,KW=5.66,7.5,3.55; kr=KD/2; kt=KH-kr; q=math.degrees(math.acos(KW/2/kr))
    key=LineString([(KW/2,kt)]+arc(kr,q,q-(180+2*q),200)+[(-KW/2,kt),(KW/2,kt)]); key=LineString([turn(*p) for p in key.coords])
    bare=unary_union([rect(x,y,w+.1,h+.1,a) for _,x,y,w,h,a,_ in pads]+[Point(p).buffer(PADD/2+.05) for p in HOLES.values()])
    kp=key.difference(bare.buffer(.075+.13))
    for l in getattr(kp,'geoms',[kp]): ts.line(.15,list(l.coords))
    from shapely.geometry import Polygon
    kz=Polygon(list(key.coords))
    print('keyhole: wire hole pads inside by',{n:round(kz.exterior.distance(Point(p).buffer(PADD/2)),2) if kz.contains(Point(p).buffer(PADD/2)) else 'NO' for n,p in HOLES.items()},'middle LED inside',kz.contains(rect(0,0,2,2,0)),'line kept %.0f%%'%(100*kp.length/key.length),'bodies over line',[i for i,b in enumerate(parts) if b.intersects(key)])
# the logo's D on the cap side, upright when fitted (the sub is drawn a quarter turn round), as big as fits
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','deck-board','logo')); from shape import logo
from shapely.geometry import MultiPolygon
mark=MultiPolygon([p for p in sorted(logo(0,0).geoms,key=lambda p:p.bounds[2])[:4]]); x0_,y0_,x1_,y1_=mark.bounds
mark=affinity.translate(mark,-(x0_+x1_)/2,-(y0_+y1_)/2)
mark=affinity.affine_transform(mark,[-1,0,0,-1,0,0] if KIND=='speaker' else [0,-1,1,0,0,0])
room=board.buffer(-1.5).difference(unary_union([t.buffer(1.2) for t in TXT]+[Point(p).buffer(PADD/2+1.2) for p in HOLES.values()]))
hull=mark.convex_hull; best=None
for k in range(100,260,2):
    for cx in range(-30,31):
        for cy in range(-40,31):
            c=(cx*.1,cy*.1)
            if room.contains(affinity.translate(affinity.scale(hull,k/100,k/100,origin=(0,0)),*c)):
                v=(k,-round(math.hypot(*c),3))
                if best is None or v>best[0]: best=(v,c)
k=best[0][0]/100; mk=affinity.translate(affinity.scale(mark,k,k,origin=(0,0)),*best[1])
for p in mk.geoms:
    cut=Polygon(p.interiors[0]).centroid.x if p.interiors else 0
    for half in ([p] if not p.interiors else [p.intersection(box(-99,-99,cut,99)),p.intersection(box(cut,-99,99,99))]):
        for z in getattr(half,'geoms',[half]):
            assert not z.interiors; bs.region(z.exterior.coords)
print(f'D mark: scale {k}, {4.849*k:.1f} x {3.648*k:.1f} mm, centre {best[1]}, thinnest line {.197*k:.2f} gap {.23*k:.2f}, tented vias under it',[(round(x,1),round(y,1)) for _,x,y in vias if mk.intersects(Point(x,y).buffer(.15))])
for q,n in ((top,'GTL'),(tm,'GTS'),(tp,'GTP'),(ts,'GTO'),(bot,'GBL'),(bm,'GBS'),(bs,'GBO'),(ed,'GKO')): q.save(NAME+'.'+n)
with open(os.path.join(OUT,NAME+'-PTH.DRL'),'w',newline='\n') as d:
    d.write('M48\nMETRIC,TZ\nFMAT,2\nT1C0.300\nT2C0.500\n%\nG90\nG05\nT1\n'+''.join(f'X{x:.3f}Y{y:.3f}\n' for _,x,y in vias)+'T2\n'+''.join(f'X{x:.3f}Y{y:.3f}\n' for x,y in HOLES.values())+'T0\nM30\n')
with zipfile.ZipFile(os.path.join(HERE,NAME+'-gerbers.zip'),'w',zipfile.ZIP_DEFLATED) as z:
    for n in sorted(os.listdir(OUT)): z.write(os.path.join(OUT,n),n)
with open(os.path.join(HERE,'BOM.csv'),'w',newline='') as o:
    c=csv.writer(o); c.writerow(['Comment','Designator','Footprint','JLCPCB Part #'])
    c.writerow(['SK6805-EC20',','.join(f'LED{i+1}' for i in range(N+1)),'LED-SMD_4P-L2.0-W2.0','C2890036'])
    c.writerow(['100nF 16V X7R',','.join(f'C{i+1}' for i in range(len(CAPS))),'C0402','C1525'])
with open(os.path.join(HERE,'CPL.csv'),'w',newline='') as o:
    c=csv.writer(o); c.writerow(['Designator','Mid X','Mid Y','Layer','Rotation'])
    for i,t in enumerate(LEDS): x,y=loc(t,0,0); c.writerow([f'LED{i+1}',f'{x:.4f}mm',f'{y:.4f}mm','Top',(t-90)%360])
    c.writerow([f'LED{N+1}','0.0000mm','0.0000mm','Top',90+V['ROT']])
    for i,a in enumerate(CAPS): x,y=pol(RC,a); c.writerow([f'C{i+1}',f'{x:.4f}mm',f'{y:.4f}mm','Top',a%360])
# ---------- 1:1 PDF
mm=72/25.4; ox,oy=105*mm,200*mm
pt=lambda x,y: f'{ox+x*mm:.3f} {oy+y*mm:.3f}'
ring=list(board.exterior.coords); s=['0.4 w',pt(*ring[0])+' m']+[pt(*q)+' l' for q in ring[1:]]+['S']
s+=[pt(-25,-20)+' m',pt(25,-20)+' l','S']+[l for k in range(6) for l in (pt(-25+10*k,-21.5)+' m',pt(-25+10*k,-18.5)+' l','S')]
s+=['BT /F1 10 Tf '+pt(-25,-27)+' Td (This line must measure 50 mm. Print at 100%, not "fit to page".) Tj ET','BT /F1 10 Tf '+pt(-25,14)+f' Td ({NAME}: cut out and try over the pegs) Tj ET']
st='\n'.join(s).encode()
ob=[b'<</Type/Catalog/Pages 2 0 R>>',b'<</Type/Pages/Kids[3 0 R]/Count 1>>',b'<</Type/Page/Parent 2 0 R/MediaBox[0 0 595.276 841.89]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>/ViewerPreferences<</PrintScaling/None>>>>',b'<</Length %d>>stream\n'%len(st)+st+b'\nendstream',b'<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>']
ob[0]=b'<</Type/Catalog/Pages 2 0 R/ViewerPreferences<</PrintScaling/None>>>>'; ob[2]=ob[2].replace(b'/ViewerPreferences<</PrintScaling/None>>',b'')
b=b'%PDF-1.4\n';off=[]
for i,o in enumerate(ob): off.append(len(b)); b+=b'%d 0 obj\n'%(i+1)+o+b'\nendobj\n'
x=len(b); b+=b'xref\n0 6\n0000000000 65535 f \n'+b''.join(b'%010d 00000 n \n'%q for q in off)+b'trailer<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n'%x
open(os.path.join(HERE,'paper-fit-check.pdf'),'wb').write(b)
