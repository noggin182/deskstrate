"""after moving the USB socket: keep every other trace, reroute only the ones that go to it"""
from make_deck import *
old=pickle.load(open('archive-2026-12-11-before-usb-move/routed.pkl','rb'))
mv=['VIN','VBUS','DP','DM']; kept=[i for i in old if i['net'] not in mv]
import itertools
for o in itertools.permutations(mv):
    its=list(items)+kept; ok=1
    for n in o:
        r=route(n,its)
        if r is None: ok=0; break
        its+=r
    print(o,ok)
    if ok:
        new=its[len(items):]; pickle.dump(new,open('routed.pkl','wb')); print('vias',sum(i['k']=='via' for i in new),'was',sum(i['k']=='via' for i in old)); break
