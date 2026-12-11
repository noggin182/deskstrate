"""final touches: U1/U3 moved, LED0 test pad gone. Keep the traces that don't go there, reroute the rest. final.py <seed>"""
from make_deck import *
import subprocess
sd=int(sys.argv[1]); rnd=random.Random(sd)
old=pickle.load(open('archive-2026-12-11-before-final-touches/routed.pkl','rb'))
mv=['DM','DP','VBUS','CC1','CC2','QB','DTR','RTS','LED0','3V','RX','TX']; drop=list(mv)
kept=[i for i in old if i['net'] not in drop]
key={n:i+rnd.uniform(-5,5)*(sd>0) for i,n in enumerate(mv)}; mv.sort(key=key.get)
for a in range(10):
    its=list(items)+kept; bad=None
    for n in mv:
        r=route(n,its)
        if r is None: bad=n; break
        its+=r
    if not bad: break
    mv.remove(bad); mv.insert(rnd.randint(0,1),bad)
else: sys.exit(f'{sd} no route {bad}')
new=its[len(items):]; pickle.dump(new,open(f'cand_{sd}.pkl','wb'))
src=open('finish.py',encoding='utf8').read().replace("'routed.pkl'",f"'cand_{sd}.pkl'").replace("'deck.pkl'",f"'deckcand_{sd}.pkl'")
open(f'fin_{sd}.py','w',encoding='utf8').write(src)
o=subprocess.run([sys.executable,f'fin_{sd}.py'],capture_output=True,text=True); out=o.stdout
os.remove(f'fin_{sd}.py'); os.path.exists(f'deckcand_{sd}.pkl') and os.remove(f'deckcand_{sd}.pkl')
pr=out.split('PROBLEMS:')[-1].strip().split('\n')
print(sd,'vias',sum(i['k']=='via' for i in new),'was',sum(i['k']=='via' for i in old),'len',round(sum(LineString(i['p']).length for i in new if i['k']=='trace')),len(pr),pr[:6],o.stderr[-300:],flush=True)
