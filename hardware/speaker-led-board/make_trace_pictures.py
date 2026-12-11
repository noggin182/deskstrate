"""Draws the real copper from make_board.py as SVGs: <board>-<led|cap>-traces.svg in previews/."""
import runpy,sys,os,math
from shapely.geometry import LineString
H=os.path.dirname(os.path.abspath(__file__))
COL={'5V':'#ff6a5c','GND':'#6fc3f0'}; DATA='#ffd23f'
col=lambda n: COL.get(n,DATA)
for kind in('speaker','sub'):
    sys.argv=['make_board.py',kind]; g=runpy.run_path(os.path.join(H,'make_board.py'))
    for side in('led','cap'):
        m=1 if side=='led' else -1; rot=0 if kind=='speaker' else (-90 if side=='led' else 90)
        P=lambda x,y:f'{m*x:.2f} {-y:.2f}'
        ring=lambda c:'M'+'L'.join(P(*q) for q in c)+'Z'
        poly=lambda p:ring(p.exterior.coords)+''.join(ring(i.coords) for i in p.interiors)
        line=lambda n,w,p:f'<path d="M{"L".join(P(*q) for q in LineString(p).simplify(.01).coords)}" fill="none" stroke="{col(n)}" stroke-width="{max(w,.22)}" stroke-linecap="round" stroke-linejoin="round"/>'
        dot=lambda x,y,r,f:f'<circle cx="{m*x:.2f}" cy="{-y:.2f}" r="{r}" fill="{f}"/>'
        s=f'<g transform="rotate({rot})"><path d="{poly(g["board"])}" fill="#1b1715"/>'
        txt=[]
        def label(x,y,t,size,fill,dx=0,dy=0,anchor='middle'):
            x,y=m*x,-y; a=math.radians(rot); X,Y=x*math.cos(a)-y*math.sin(a),x*math.sin(a)+y*math.cos(a)
            txt.append(f'<text x="{X+dx:.2f}" y="{Y+dy:.2f}" font-size="{size}" text-anchor="{anchor}" fill="{fill}">{t}</text>')
        if side=='cap':
            s+=f'<path d="{poly(g["pour"].simplify(.01))}" fill="#6fc3f0" fill-opacity=".38" fill-rule="evenodd"/>'
            s+=''.join(line(*t) for t in g['btr'])
        else:
            for n,x,y in [(None,0,0)]: pass
            loc=g['loc']; k=len(g['LEDS'])
            spots=[(*loc(t,0,0),t-90) for t in g['LEDS']]+[(0,0,g['V']['ROT'])]
            for x,y,a in spots: s+=f'<rect x="-1" y="-1" width="2" height="2" rx=".15" transform="translate({P(x,y)}) rotate({-a})" fill="#fff" fill-opacity=".16" stroke="#fff" stroke-opacity=".55" stroke-width=".06"/>'
            s+=''.join(line(*t) for t in g['traces'])
            for n,x,y,w,h,a,_ in g['pads']: s+=f'<rect x="{-w/2}" y="{-h/2}" width="{w}" height="{h}" transform="translate({P(x,y)}) rotate({-a})" fill="{col(n)}"/>'
            for i,(x,y,a) in enumerate(spots): label(x,y,str(i+1),.95,'#fff',dy=.33)
        for n,x,y in g['vias']: s+=dot(x,y,.3,col(n))+dot(x,y,.13,'#1b1715')
        for n,(x,y) in g['HOLES'].items():
            s+=dot(x,y,.55,col(n))+dot(x,y,.25,'#000')
            if side=='cap':
                if kind=='speaker': label(x,y,n,.85,'#fff',dx=-.7 if -x<0 else .7,dy=.3,anchor='end' if -x<0 else 'start')
                else: label(x,y,n,.85,'#fff',**{'GND':dict(dx=.7,dy=.4,anchor='start'),'DIN':dict(dx=.6,dy=-.15,anchor='start'),'5V':dict(dy=1.35),'DOUT':dict(dx=-.65,dy=.6,anchor='end')}[n])
            else: pass
        V=10
        open(os.path.join(H,'previews',f'{kind}-{side}-traces.svg'),'w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="-{V} -{V} {2*V} {2*V}" width="1000" height="1000" font-family="system-ui,Arial,sans-serif" font-weight="600">{s}</g>{"".join(txt)}</svg>')
