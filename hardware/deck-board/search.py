"""try many routing orders, keep the first that passes every check: search.py <seed>"""
import sys,os,subprocess,random,pickle
from make_deck import *
sd=int(sys.argv[1]); rnd=random.Random(sd)
nets=list(NETS)
keys={n:i+rnd.uniform(-4,4)*(sd>0) for i,n in enumerate(nets)}; nets.sort(key=keys.get)
for attempt in range(10):
    its=list(items); fail=None
    for n in nets:
        r=route(n,its)
        if r is None: fail=n; break
        its+=r
    if not fail: break
    nets.remove(fail); nets.insert(max(0,rnd.randint(0,2)),fail)
else: sys.exit(f'{sd} no route {fail}')
routed=its[len(items):]; pickle.dump(routed,open(f'cand_{sd}.pkl','wb'))
src=open('finish.py',encoding='utf8').read().replace("'routed.pkl'",f"'cand_{sd}.pkl'").replace("'deck.pkl'",f"'deckcand_{sd}.pkl'")
open(f'fin_{sd}.py','w',encoding='utf8').write(src)
o=subprocess.run([sys.executable,f'fin_{sd}.py'],capture_output=True,text=True).stdout
os.remove(f'fin_{sd}.py'); os.path.exists(f'deckcand_{sd}.pkl') and os.remove(f'deckcand_{sd}.pkl')
pr=o.split('PROBLEMS:')[-1].strip().split('\n')
print(sd,'vias',sum(i['k']=='via' for i in routed),'len',round(sum(LineString(i['p']).length for i in routed if i['k']=='trace')),'extra',o.count('extra'),len(pr),sorted({q.strip() for q in pr})[:4],flush=True)
