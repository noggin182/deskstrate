import finish as fn
from make_deck import *
import zipfile,csv,shutil
if fn.problems: sys.exit('fix problems first')
f=lambda v: f'{round(v*1e6):d}'
class GB:
    def __init__(s,func,neg=False): s.h=['%FSLAX46Y46*%','%MOMM*%',f'%TF.FileFunction,{func}*%',f'%TF.FilePolarity,{"Negative" if neg else "Positive"}*%'];s.ap={};s.b=['G01*']
    def use(s,k):
        s.ap.setdefault(k,10+len(s.ap)); s.b.append(f'D{s.ap[k]}*')
    def pt(s,x,y,d): s.b.append(f'X{f(x)}Y{f(H-y)}D0{d}*')
    def flash(s,k,x,y): s.use(k); s.pt(x,y,3)
    def line(s,w,p): s.use(('C',w)); s.pt(*p[0],2); [s.pt(*q,1) for q in p[1:]]
    def ring(s,c): c=list(c); s.b.append('G36*'); s.pt(*c[0],2); [s.pt(*q,1) for q in c[1:]]; s.b.append('G37*')
    def poly(s,g):
        for p in sorted(getattr(g,'geoms',[g]),key=lambda p:-Polygon(p.exterior).area):
            s.ring(p.exterior.coords)
            if p.interiors:
                s.b.append('%LPC*%'); [s.ring(r.coords) for r in p.interiors]; s.b.append('%LPD*%')
    def save(s,path):
        L=s.h+[f'%ADD{d}C,{k[1]:.4f}*%' if k[0]=='C' else f'%ADD{d}R,{k[1]:.4f}X{k[2]:.4f}*%' for k,d in s.ap.items()]
        open(path,'w',newline='\n').write('\n'.join(L+['%LPD*%']+s.b+['M02*'])+'\n')
def layers(): return dict(GTL=GB('Copper,L1,Top'),GBL=GB('Copper,L2,Bot'),GTS=GB('Soldermask,Top',1),GBS=GB('Soldermask,Bot',1),GTO=GB('Legend,Top'),GBO=GB('Legend,Bot'),GTP=GB('Paste,Top'),GBP=GB('Paste,Bot'),GKO=GB('Profile,NP'))
def drill(path,rows,slots,kind):
    dia=sorted({round(d,3) for d,_,_ in rows}|{w for w,*_ in slots}); L=['M48',f'; #@! TF.FileFunction,{kind}','METRIC,TZ','FMAT,2']+[f'T{i+1}C{d:.3f}' for i,d in enumerate(dia)]+['%','G90','G05']
    for i,d in enumerate(dia):
        L.append(f'T{i+1}'); L+=[f'X{x:.3f}Y{H-y:.3f}' for e,x,y in rows if round(e,3)==d]+[z for w,a,b,c,e in slots if w==d for z in(f'G00X{a:.3f}Y{H-b:.3f}','M15',f'G01X{c:.3f}Y{H-e:.3f}','M16','G05')]
    open(path,'w',newline='\n').write('\n'.join(L+['T0','M30'])+'\n')
def write(name,ly,pth,npth_,sl):
    d=os.path.join(HERE,name,'gerbers'); shutil.rmtree(d,ignore_errors=True); os.makedirs(d)
    for e,g in ly.items():
        if len(g.b)>1: g.save(os.path.join(d,f'{name}.{e}'))
    if pth or sl: drill(os.path.join(d,f'{name}-PTH.DRL'),pth,sl,'Plated,1,2,PTH')
    if npth_: drill(os.path.join(d,f'{name}-NPTH.DRL'),npth_,[],'NonPlated,1,2,NPTH')
    with zipfile.ZipFile(os.path.join(HERE,name,name+'-gerbers.zip'),'w',zipfile.ZIP_DEFLATED) as z:
        for n in sorted(os.listdir(d)): z.write(os.path.join(d,n),n)
# ---------- deck board
ly=layers()
for l,e in(('T','GTL'),('B','GBL')):
    g=ly[e]
    for p in fn.pour[l]: g.poly(p.simplify(.004))
    for it in fn.items:
        if l not in it['L'] : continue
        x0,y0,x1,y1=it['g'].bounds
        if it['k']=='trace': g.line(round(it['w'],3),it['p'])
        elif it['k']=='smd': g.flash(('R',x1-x0,y1-y0),*it['c'])
        elif it['k'] in('via','th','smd') and abs((x1-x0)-(y1-y0))<.01: g.flash(('C',x1-x0),*it['c'])
        else: g.poly(it['g'])
for c in fn.CUT:
    x0,y0,x1,y1=c.bounds; ly['GBL'].flash(('R',x1-x0,y1-y0),(x0+x1)/2,(y0+y1)/2)
for l,e in(('T','GTS'),('B','GBS')):
    for m in mask[l]:
        x0,y0,x1,y1=m.bounds
        if len(m.exterior.coords)==5 or (abs(m.area-((x1-x0)*(y1-y0)))<.03): ly[e].flash(('R',round(x1-x0,4),round(y1-y0,4)),(x0+x1)/2,(y0+y1)/2)
        elif abs((x1-x0)-(y1-y0))<.01: ly[e].flash(('C',round(x1-x0,4)),(x0+x1)/2,(y0+y1)/2)
        else: ly[e].poly(m)
for it in fn.items:
    if it['k']=='smd': x0,y0,x1,y1=it['g'].bounds; ly['GBP'].flash(('R',x1-x0,y1-y0),*it['c'])
for l,e in(('T','GTO'),('B','GBO')):
    for k_,w,p in silk[l]: ly[e].poly(p) if k_=='P' else ly[e].line(w,p)
def outline(g,poly): g.line(.1,list(poly.exterior.coords)); [g.line(.1,list(r.coords)) for r in poly.interiors]
outline(ly['GKO'],board)
for c in cutouts: outline(ly['GKO'],c)
write('deck-board',ly,[(d,x,y) for d,x,y,p in drills if p],[(d,x,y) for d,x,y,p in drills if not p],slots)
# ---------- plate and frame (same outline and screw holes)
W=54.73
def flat(name,opens,art):
    o=box(2.54,2.54,W-2.54,H-2.54).buffer(2.54,64); holes=[(2.7,x-P,y) for x,y in SCREW if x>P]
    body=o.difference(unary_union(opens)); cu=body.buffer(-.5).difference(unary_union([Point(x,y).buffer(1.35+.5,32) for _,x,y in holes]))
    ly=layers()
    for e in('GTL','GBL'): ly[e].poly(cu)
    for e in('GTS','GBS'):
        for d,x,y in holes: ly[e].flash(('C',d+.1),x,y)
    outline(ly['GKO'],o); [outline(ly['GKO'],q) for q in opens]
    save=silk['B'][:]; silk['B'].clear(); silk['T'].clear(); 
    def jl(x,y):
        s='JLCJLCJLCJLC'; k=.65
        for i,ch in enumerate(s):
            for st in fn.FONT[ch]: ly['GBO'].line(.15,[(W-(x+(i*1.4+px)*k),y-(py-.7)*k) for px,py in st])
    if art: [ly['GTO'].poly(a) for a in art]
    for a in art or []:
        assert body.buffer(-.3).contains(a) and all(a.distance(Point(x,y))>2.6 for _,x,y in holes),'text too near an edge or screw'
    write(name,ly,[],holes,[])
    return body
sq=[box(x-P-7,y-7,x-P+7,y+7) for x in KX for y in KY]
flat('switch-plate',sq,None)
OX=W/2-23.8125/2-11.55-.5; OY=KY[0]-9.1-.5
win=box(OX+2,OY+2,W-OX-2,H-OY-2).buffer(2,32)
def art(fn_,x,base):
    K=40; a=np.fromfile(os.path.join(HERE,fn_),np.uint8).reshape(6*K,30*K)>127; b=[]
    for j,row in enumerate(a):
        e=np.flatnonzero(np.diff(np.r_[0,row.astype(int),0])); b+=[box(x+s/K,base-4+j/K,x+t/K,base-4+(j+1)/K) for s,t in zip(e[::2],e[1::2])]
    return unary_union(b).simplify(.012)
sys.path.insert(0,os.path.join(HERE,'logo')); from shape import logo
# 'rev' and '0.3' closed up by REVGAP, the pair kept centred between its two screws (34.41 and 52.19)
REVGAP=.8; g_=art('rev.raw',37.69,3.54); w_=sorted(g_.geoms,key=lambda q:q.bounds[0]); cut_=max(range(1,len(w_)),key=lambda i:w_[i].bounds[0]-max(q.bounds[2] for q in w_[:i])); from shapely import affinity
rev=unary_union(w_[:cut_]+[affinity.translate(q,-REVGAP) for q in w_[cut_:]]); rev=affinity.translate(rev,(34.41+52.19)/2-(rev.bounds[0]+rev.bounds[2])/2)
print('rev 0.3 spans',[round(v,2) for v in rev.bounds],'gap was',round(w_[cut_].bounds[0]-max(q.bounds[2] for q in w_[:cut_]),2),'shifted by',round(rev.bounds[0]-g_.bounds[0],2))
A=[p for g in(art('nog.raw',5.7,3.65),logo(5.55,H-3.14),rev) for p in getattr(g,'geoms',[g])]
body=flat('frame',[win],A)
# ---------- parts list, placement for assembly (underside), 1:1 paper check
LC={'SK6812MINI-E':('C5378731','SK6812MINI-EA'),'100nF':('C49678','0805'),'10uF':('C15850','0805'),'SS34':('C8678','SMA'),'74AHCT1G125':('C7484','SOT-23-5'),'CH340C':('C7464026','SOP-16'),'USBLC6-2SC6':('C2827654','SOT-23-6'),'MMBT3904':('C20526','SOT-23'),'5.1k':('C27834','0805'),'10k':('C17414','0805'),'USB-C 16P':('C165948','TYPE-C-31-M-12'),'Kailh socket':('C41430893','MX hot-swap socket')}
with open(os.path.join(HERE,'deck-board','BOM.csv'),'w',newline='') as o:
    c=csv.writer(o); c.writerow(['Comment','Designator','Footprint','JLCPCB Part #'])
    for v,(q,fp) in LC.items(): c.writerow([v,','.join(p[0] for p in parts if p[1]==v),fp,q])
with open(os.path.join(HERE,'deck-board','CPL.csv'),'w',newline='') as o:
    c=csv.writer(o); c.writerow(['Designator','Mid X','Mid Y','Layer','Rotation'])
    for ref,v,x,y,a in parts:
        if v=='Kailh socket': x,y=x-.635,y-3.79  # middle of the two pads
        if v=='SK6812MINI-E': a=0  # C5378731 (-EA): JLC's drawing matches our pads unturned. The plain -E, C5149201, needed 180
        if v=='USB-C 16P': y,a=Y0+1.58,180  # JLC's origin for this part
        if v in LC: c.writerow([ref,f'{x:.3f}mm',f'{H-y:.3f}mm','Bottom',a])
mm=72/25.4
def page(items_,title,ox,oy):
    q=lambda x,y: f'{(ox+x)*mm:.3f} {(oy-y)*mm:.3f}'; s=['0.4 w']
    for g in items_:
        c=list(g.exterior.coords) ; s+=[q(*c[0])+' m']+[q(*z)+' l' for z in c[1:]]+['S']
    return s+['BT /F1 9 Tf '+q(0,-4)+f' Td ({title}) Tj ET']
hl=[Point(x,y).buffer(d/2,16) for d,x,y,p in drills if d>.5]
keysq=[rect(x,y,14,14) for x in KX for y in KY]
s=page([board]+hl+cutouts+[rect(UX,Y0,8.94,7.35)],'Deck board, from the top. USB-C outline is on the underside.',20,285)
s+=page([board]+[affinity.scale(h,-1,1,origin=(T/2,0)) for h in hl]+[box(0,0,22.86,H),box(T-22.86,0,T,H)],'Deck board, from UNDERNEATH, with the two Lego mounts',20,222)
fh=[Point(x-P,y).buffer(1.35) for x,y in SCREW if x>P]
s+=page([body if False else Polygon(body.exterior),win]+fh,'Frame',20,159)+page([Polygon(body.exterior)]+sq+fh,'Switch plate',110,159)
q=lambda x,y:f'{x*mm:.2f} {y*mm:.2f}'
s+=[q(20,90)+' m',q(120,90)+' l','S']+[z for k in range(11) for z in(q(20+10*k,88.5)+' m',q(20+10*k,91.5)+' l','S')]+['BT /F1 10 Tf '+q(20,83)+' Td (This line must measure 100 mm. Print at 100% / actual size.) Tj ET']
st='\n'.join(s).encode('latin1')
ob=[b'<</Type/Catalog/Pages 2 0 R/ViewerPreferences<</PrintScaling/None>>>>',b'<</Type/Pages/Kids[3 0 R]/Count 1>>',b'<</Type/Page/Parent 2 0 R/MediaBox[0 0 595.276 841.89]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>>>',b'<</Length %d>>stream\n'%len(st)+st+b'\nendstream',b'<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>']
b=b'%PDF-1.4\n';off=[]
for i,o in enumerate(ob): off.append(len(b)); b+=b'%d 0 obj\n'%(i+1)+o+b'\nendobj\n'
x=len(b); b+=b'xref\n0 6\n0000000000 65535 f \n'+b''.join(b'%010d 00000 n \n'%z for z in off)+b'trailer<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n'%x
open(os.path.join(HERE,'paper-fit-check.pdf'),'wb').write(b)
# ---------- previews, drawn back from the finished gerbers
import warnings; warnings.simplefilter('ignore')
from gerbonara import LayerStack
os.makedirs(os.path.join(HERE,'previews'),exist_ok=True)
for n in('deck-board','switch-plate','frame'):
    ls=LayerStack.open(os.path.join(HERE,n,'gerbers'),overrides={r'.*GKO':'mechanical outline',r'.*-PTH.DRL':'drill plated',r'.*NPTH.DRL':'drill nonplated',r'.*GTL':'top copper',r'.*GTS':'top mask',r'.*GTO':'top silk',r'.*GBL':'bottom copper',r'.*GBS':'bottom mask',r'.*GBO':'bottom silk',r'.*GTP':'top paste',r'.*GBP':'bottom paste'},autoguess=False); print(n,ls.board_bounds())
    for side in('top','bottom'): open(os.path.join(HERE,'previews',f'{n}-{side}.svg'),'w',encoding='utf8').write(str(ls.to_pretty_svg(side=side)))
