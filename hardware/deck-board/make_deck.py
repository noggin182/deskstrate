"""Deck board: Feather headers + proto area on the left, 2x2 hot-swap keys on the right, USB-C underneath.
All mm. x right, y DOWN, seen from the TOP for both layers (gerbers flip y). Routes itself, checks itself, writes JLCPCB files."""
import math,heapq,sys,json,os,pickle,random
import numpy as np, shapely
from shapely.geometry import Point,LineString,Polygon,box,MultiPolygon
from shapely.ops import unary_union
from shapely import affinity
T,H=78.86,50.8; UX=T/2; P=24.13
HERE=os.path.dirname(os.path.abspath(__file__))
board=box(2.54,2.54,T-2.54,H-2.54).buffer(2.54,64)
items=[]   # copper: dict(net,layers,geom,kind)  kind: th, smd, trace, via
drills=[]  # (dia,x,y,plated)  ; slots (w,x1,y1,x2,y2)
slots=[]; cutouts=[]; parts=[]; keep=[]   # keep=(geom, clearance-from-copper)
mask={'T':[], 'B':[]}; silk={'T':[], 'B':[]}
def rect(x,y,w,h): return box(x-w/2,y-h/2,x+w/2,y+h/2)
def th(net,x,y,d=1.6,dr=1.0):
    g=Point(x,y).buffer(d/2,32); items.append(dict(net=net,L='TB',g=g,k='th',c=(x,y)))
    drills.append((dr,x,y,1)); [mask[l].append(g.buffer(.05)) for l in 'TB']
def smd(net,x,y,w,h,L='B',part=None):
    g=rect(x,y,w,h); items.append(dict(net=net,L=L,g=g,k='smd',c=(x,y))); mask[L].append(g.buffer(.05))
def tr(net,w,pts,L): items.append(dict(net=net,L=L,g=LineString(pts).buffer(w/2,16),k='trace',w=w,p=pts))
def npth(d,x,y,cl=.3): drills.append((d,x,y,0)); keep.append((Point(x,y).buffer(d/2,32),cl)); [mask[l].append(Point(x,y).buffer(d/2+.05)) for l in 'TB']
u=lambda x:T-x     # underside x -> top-view x
# ---- Feather headers, proto
LP=['RST','3V','3V','GND','A0','A1','A2','A3','A4','A5','SCK','MOSI','MISO','RX','TX','DB']
RP=['BAT','EN','5V','D13','D12','D11','D10','D9','D6','D5','SCL','SDA']
ys=[round(6.35+2.54*i,3) for i in range(16)]
for n,y in zip(LP,ys):
    th(n,1.27,y); th(n,3.81,y); n!='GND' and tr(n,.4,[(1.27,y),(3.81,y)],'B')
for n,y in zip(RP,ys[4:]): th(n,21.59,y); th(n,19.05,y); tr(n,.4,[(19.05,y),(21.59,y)],'B')
free=0
for k in range(7):
    for i,y in enumerate(ys):
        if k==0 or (k==6 and i>=4): continue
        th(f'NC{free}',round(3.81+2.54*k,3),y); free+=1
assert free==84
for k in range(5):
    th('3V',6.35+2.54*k,3.81); th('GND',6.35+2.54*k,46.99)
tr('3V',.6,[(6.35,3.81),(16.51,3.81)],'B')
for y in ys[1:4]: th('5V',21.59,y)
tr('5V',.6,[(21.59,ys[1]),(21.59,ys[3])],'B')
th('LEDOUT',21.59,ys[0])  # last key LED's data out, for adding more LEDs
# ---- screw holes (plated ring, not connected)
SCREW=[(x,y) for y in(2.54,48.26) for x in(2.54,20.32,26.67,58.54,76.32)]
for i,(x,y) in enumerate(SCREW): th(f'H{i}',x,y,3.8,2.7)
# ---- keys
KX=[39.589,63.401]; KY=[15.875,34.925]
KN=dict(TL=(KX[0],KY[0],'D5'),BL=(KX[0],KY[1],'D6'),TR=(KX[1],KY[0],'D10'),BR=(KX[1],KY[1],'D11'))
chain=['TL','BL','TR','BR']; dn=['LED0','LED1','LED2','LED3','LEDOUT']
led=[]
for i,k in enumerate(chain):
    x,y,n=KN[k]
    npth(3.9,x,y); npth(3.05,x+2.54,y-5.08,.2); npth(3.05,x-3.81,y-2.54); npth(1.8,x-5.08,y); npth(1.8,x+5.08,y)
    smd(n,x-7.36,y-2.5,2.55,2.5); smd('GND',x+6.09,y-5.08,2.55,2.5)
    cy=y+4.95; led.append((x,cy))
    c=rect(x,cy,3.6,3.2); cutouts.append(c); keep.append((c,.25)); [mask[l].append(c.buffer(.05)) for l in 'TB']
    smd('5V',x+2.8,cy+.75,1.5,.9); smd(dn[i+1],x+2.8,cy-.75,1.5,.9); smd(dn[i],x-2.8,cy+.75,1.5,.9); smd('GND',x-2.8,cy-.75,1.5,.9)
    parts.append((f'LED{i+1}','SK6812MINI-E',x,cy,0)); parts.append((f'SW{i+1}','Kailh socket',x,y,0))
def r0805(ref,val,n1,n2,x,y,vert=False):
    a=.9
    if vert: smd(n1,x,y-a,1.45,1.0); smd(n2,x,y+a,1.45,1.0)
    else: smd(n1,x-a,y,1.0,1.45); smd(n2,x+a,y,1.0,1.45)
    if ref: parts.append((ref,val,x,y,90 if vert else 0))
for i,(x,cy) in enumerate(led): r0805(f'C{i+1}','100nF','5V','GND',x+5.2,cy+1.4,True)
# ---- USB-C (HRO TYPE-C-31-M-12), underneath, opening 1.3 past the board edge (Y0=3.65 would be flush)
OV=1.3; Y0=round(3.65-OV,3)
for px,w,n in((-3.25,.6,'GND'),(-2.45,.6,'VBUS'),(-1.75,.3,'u1'),(-1.25,.3,'CC1'),(-.75,.3,'DM'),(-.25,.3,'DP'),(.25,.3,'DM'),(.75,.3,'DP'),(1.25,.3,'u3'),(1.75,.3,'CC2'),(2.45,.6,'VBUS'),(3.25,.6,'GND')):
    short=n[0] in 'uC'; smd(n,UX+px,Y0+4.045 if short else Y0+4.285,w,1.45 if short else 1.93)
for s in(-1,1):
    for yy,ln,dl in((Y0+3.13,2.4,1.7),(Y0-1.05,2.0,1.2)):
        x=UX+s*4.32; g=unary_union([LineString([(x+o,yy-(ln-1.0)/2),(x+o,yy+(ln-1.0)/2)]).buffer(.5,16) for o in(0,s*.15)]).convex_hull   # datasheet's 1.0 wide on the contact side, a bit more outside for strength
        items.append(dict(net='GND',L='TB',g=g,k='th',c=(x,yy))); slots.append((.6,x,yy-(dl-.6)/2,x,yy+(dl-.6)/2))
        mask['B'].append(g.buffer(.05)); mask['T'].append(LineString([(x,yy-(dl-.6)/2),(x,yy+(dl-.6)/2)]).buffer(.35))
    npth(.65,UX+s*2.89,Y0+2.6,.25)
tr('DP',.2,[(UX-.25,7.2-OV),(UX-.25,6.5-OV),(UX+.75,6.5-OV),(UX+.75,7.2-OV)],'B')
tr('DM',.2,[(UX-.75,8.7-OV),(UX-.75,9.25-OV),(UX+.25,9.25-OV),(UX+.25,8.7-OV)],'B')
parts.append(('J1','USB-C 16P',UX,Y0,0))
# ---- 5V in: bridge (joined), diode, 10uF.  positions given as seen from underneath, so pass u()
cuts=[]
def cutpad(n1,n2,ux,y):   # two pads joined by a bare trace you can cut (a solder blob rejoins them); n1 is on the right seen from underneath
    r0805(None,'',n1,n2,u(ux),y); cuts.append((u(ux),y))
cutpad('VIN','VBUS',49.66,11)
smd('VIN',u(46.7),2.4,1.8,2.5); smd('5V',u(46.7),6.4,1.8,2.5); parts.append(('D1','SS34',u(46.7),4.4,90))   # 3A, SMA, cathode away from the edge
r0805('C5','10uF','5V','GND',u(46.4),9.1)
# ---- 3V to 5V buffer (74AHCT1G125) for D9>key LEDs; always on (OE to GND). Seen from underneath: top GND A OE / bottom Y - VCC
SY=46.3
def tp(net,ux,y):      # round test pad
    g=Point(u(ux),y).buffer(.6,32); items.append(dict(net=net,L='B',g=g,k='tp',c=(u(ux),y))); mask['B'].append(g.buffer(.05))
def buf(ref,g,a,y,c,r):
    for d,n in((-.95,'GND'),(0,a),(.95,'GND')): smd(n,u(g+d),SY-1.1375,.6,1.325)
    for d,n in((-.95,y),(.95,'5V')): smd(n,u(g+d),SY+1.1375,.6,1.325)
    parts.append((ref,'74AHCT1G125',u(g),SY,90))
    r0805(c,'100nF','5V','GND',u(g+.05),SY+3.2); r0805(r,'10k',a,'GND',u(g+.05),SY-3.3)   # 10k holds the input low while the Feather boots
    v=(round(u(g-1.75),3),SY-3.3); items.append(dict(net='GND',L='TB',g=Point(v).buffer(.3,32),k='via',c=v)); tr('GND',.3,[v,(u(g-.95),SY-3.3),(u(g-.95),SY-1.2)],'B')
    tr('GND',.25,[(u(g+.95),SY-1.2),(u(g+.95),SY),(u(g-.95),SY),(u(g-.95),SY-1.2)],'B')   # OE to GND, under the chip
buf('U2',46.5,'D9','LED0','C7','R5')
# ---- USB to serial: CH340C on the Feather's 3.3V, beside the socket. Positions as seen from underneath
QX,QY=27.5,6.2   # 27.5 keeps its pads clear of the Lego mount's corner post (edge at 22.86, up to 23.09 in Adafruit's model)
#   # pins 1-8 up the right side, 9-16 down the left
CH={1:'GND',2:'RX',3:'TX',4:'3V',5:'DP',6:'DM',7:'uq7',8:'uq8',9:'uq9',10:'uq10',11:'uq11',12:'uq12',13:'DTR',14:'RTS',15:'uq15',16:'3V'}
for i in range(8):
    y=round(QY+4.445-1.27*i,3); smd(CH[i+1],u(QX+2.8),y,1.75,.6); smd(CH[16-i],u(QX-2.8),y,1.75,.6)
parts.append(('U1','CH340C',u(QX),QY,90))
r0805('C8','100nF','3V','GND',u(32.3),7.85,True)     # V3 pin
r0805('C6','100nF','GND','3V',u(26.3),13.1)          # VCC pin
EX,EY=32.8,4.2   # ESD clamp, USBLC6-2SC6: 1 IO1, 2 GND, 3 IO2 along the bottom; 6 IO1, 5 VBUS, 4 IO2 along the top
for d,n1,n2 in((-.95,'DM','DM'),(0,'GND','VBUS'),(.95,'DP','DP')): smd(n1,u(EX+d),EY+1.15,.6,1.1); smd(n2,u(EX+d),EY-1.15,.6,1.1)
parts.append(('U3','USBLC6-2SC6',u(EX),EY,0))
g_=(u(EX),EY); items.append(dict(net='GND',L='TB',g=Point(g_).buffer(.3,32),k='via',c=g_)); tr('GND',.3,[g_,(u(EX),EY+1.15)],'B')
r0805('R1','5.1k','GND','CC1',u(42.6),8.75); r0805('R2','5.1k','CC2','GND',u(31.0),16.5,True)   # CC pull-downs: ask the host for 5V
# reset: pulls RST low only while RTS is asserted (low) and DTR isn't (high). Idle, opening a port (both asserted) and CH340 off all leave RST alone
r0805('R3','10k','QB','DTR',u(29.5),13.1)
for d,n in((.95,'QB'),(-.95,'RTS')): smd(n,u(28.2+d),14.85,.6,1.3)
smd('RSTQ',u(28.2),16.95,.6,1.3); parts.append(('Q1','MMBT3904',u(28.2),15.9,90))
cutpad('RST','RSTQ',28.2,19.6)
# cut bridges are the one place two nets touch on purpose
CUT=[rect(x,y,1.0,.3) for x,y in cuts]
for c in CUT: mask['B'].append(c.buffer(.15))
for c in CUT: keep.append((c.buffer(-.05),.2))
for x,y in SCREW: keep.append((Point(x,y).buffer(3.1 if x==26.67 else 2.4,32),.1))  # 26.67: room for an M2.5 nut and washer
nscrew=len(SCREW)
# ================= router
G=.1; NX,NY=int(T/G)+1,int(H/G)+1
gx,gy=np.arange(NX)*G,np.arange(NY)*G
CL=.2
def stamp(M,g,r):
    b=g.buffer(r,8); x0,y0,x1,y1=b.bounds; i0,i1=max(0,int(x0/G)),min(NX,int(x1/G)+2); j0,j1=max(0,int(y0/G)),min(NY,int(y1/G)+2)
    if i0>=i1 or j0>=j1: return
    X,Y=np.meshgrid(gx[i0:i1],gy[j0:j1],indexing='ij'); M[i0:i1,j0:j1]|=shapely.contains_xy(b,X,Y)
def inboard(r):
    X,Y=np.meshgrid(gx,gy,indexing='ij'); return ~shapely.contains_xy(board.buffer(-r),X,Y)
IN={}
def maps(net,hw,its):
    if hw not in IN:
        M=inboard(.35+hw)
        for g,c in keep: stamp(M,g,c+hw)
        V=inboard(.35+.3)
        for g,c in keep: stamp(V,g,c+.3)
        for d,x,y,p in drills: stamp(V,Point(x,y).buffer(d/2),.15+.45)
        for w,x1,y1,x2,y2 in slots: stamp(V,LineString([(x1,y1),(x2,y2)]).buffer(w/2),.6)
        IN[hw]=(M,V)
    M=[IN[hw][0].copy(),IN[hw][0].copy()]; V=IN[hw][1].copy()
    for it in its:
        o=it['net']!=net
        for li,l in enumerate('TB'):
            if l in it['L'] and o: stamp(M[li],it['g'],CL+hw)
        if o: stamp(V,it['g'],CL+.3)
        elif it['k'] in('smd','tp'): stamp(V,it['g'],.32)
        if it['k']=='via': stamp(V,Point(it['c']).buffer(.15),.4)
    return M,V
D=[(1,0,10),(-1,0,10),(0,1,10),(0,-1,10),(1,1,14),(1,-1,14),(-1,1,14),(-1,-1,14)]
def cells(it):
    x0,y0,x1,y1=it['g'].bounds; out=[]
    sh=it['g'].buffer(-.08) if it['k']!='trace' else it['g'].buffer(-.05)
    i0,i1,j0,j1=int(x0/G),int(x1/G)+2,int(y0/G),int(y1/G)+2
    X,Y=np.meshgrid(gx[i0:min(i1,NX)],gy[j0:min(j1,NY)],indexing='ij'); m=shapely.contains_xy(sh,X,Y)
    return [(i0+a,j0+b,'TB'.index(l)) for a,b in zip(*np.nonzero(m)) for l in it['L']]
def astar(src,dst,M,V):
    tx=[c[0] for c in dst]; ty=[c[1] for c in dst]; bx0,bx1,by0,by1=min(tx),max(tx),min(ty),max(ty); dst=set(dst)
    def h(i,j):
        dx=max(bx0-i,0,i-bx1); dy=max(by0-j,0,j-by1); return 10*max(dx,dy)+4*min(dx,dy)
    best={};par={};q=[]
    for s in src: best[s]=0; heapq.heappush(q,(h(s[0],s[1]),0,s))
    while q:
        f,g,c=heapq.heappop(q)
        if g>best.get(c,1e9): continue
        if c in dst:
            path=[c]
            while c in par: c=par[c]; path.append(c)
            return path[::-1]
        i,j,l=c; m=M[l]
        for dx,dy,w in D:
            a,b=i+dx,j+dy
            if 0<=a<NX and 0<=b<NY and not m[a,b]:
                n=(a,b,l); ng=g+w
                if ng<best.get(n,1e9): best[n]=ng; par[n]=c; heapq.heappush(q,(ng+h(a,b),ng,n))
        if not V[i,j] and not M[1-l][i,j]:
            n=(i,j,1-l); ng=g+80
            if ng<best.get(n,1e9): best[n]=ng; par[n]=c; heapq.heappush(q,(ng+h(i,j),ng,n))
def simp(path):
    out=[path[0]]
    for a,b,c in zip(path,path[1:],path[2:]):
        if (b[0]-a[0],b[1]-a[1],b[2]-a[2])!=(c[0]-b[0],c[1]-b[1],c[2]-b[2]): out.append(b)
    return out+[path[-1]]
WID={'5V':.5,'VBUS':.3,'VIN':.5,'3V':.4}
def route(net,its):
    hw=WID.get(net,.25)/2; M,V=maps(net,hw,its); mine=[it for it in its if it['net']==net]; new=[]
    # clusters: touching copper is already joined
    cl=[]
    for it in mine:
        hit=[c for c in cl if any(set(it['L'])&set(o['L']) and it['g'].intersects(o['g']) for o in c)]
        for c in hit: cl.remove(c)
        cl.append(sum(hit,[])+[it])
    if len(cl)<2: return []
    cur=cl.pop(0)
    while cl:
        cg=unary_union([o['g'] for o in cur]); cl.sort(key=lambda c:cg.distance(unary_union([o['g'] for o in c]))); t=cl.pop(0)
        src=[c for o in cur for c in cells(o)]; dst=[c for o in t for c in cells(o)]
        p=astar(src,dst,M,V)
        if p is None: return None
        seg=[p[0]]; add=[]
        def flush(s):
            if len(s)>1:
                pts=[(round(a*G,3),round(b*G,3)) for a,b,_ in simp(s)]
                add.append(dict(net=net,L='TB'[s[0][2]],g=LineString(pts).buffer(hw,16),k='trace',w=2*hw,p=pts))
        for a,b in zip(p,p[1:]):
            if a[2]!=b[2]:
                flush(seg); x,y=round(a[0]*G,3),round(a[1]*G,3)
                add.append(dict(net=net,L='TB',g=Point(x,y).buffer(.3,32),k='via',c=(x,y))); seg=[b]
            else: seg.append(b)
        flush(seg); new+=add; cur=cur+t+add
    return new
NETS=['DM','DP','VBUS','CC1','CC2','QB','DTR','RTS','RSTQ','LED0','VIN','3V','5V','RX','TX','RST','D9','LED1','LED2','LED3','LEDOUT','D10','D5','D6','D11']
if __name__=='__main__':
    nets=NETS
    rnd=random.Random(1)
    for attempt in range(12):
        its=list(items); done={}; fail=None
        for n in nets:
            r=route(n,its)
            if r is None: fail=n; break
            its+=r; print(n,len(r),end='; ',flush=True)
        if not fail: break
        print('FAILED',fail); nets.remove(fail); nets.insert(0,fail)
    else: sys.exit('no route')
    routed=its[len(items):]; pickle.dump(routed,open(os.path.join(HERE,'routed.pkl'),'wb'))
    print('\nrouted: vias',sum(i['k']=='via' for i in routed),'length',round(sum(LineString(i['p']).length for i in routed if i['k']=='trace')))
