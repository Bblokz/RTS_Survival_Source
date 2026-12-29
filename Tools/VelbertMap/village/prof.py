import sys,collections
sys.path.insert(0,'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village')
import vellib as L, houses
C=collections.Counter(); cur=['?']
of=L.M.face
def face(self,pts,band,*a,**k):
    f=sys._getframe(1); names=[]
    while f and len(names)<4:
        n=f.f_code.co_name
        if n not in('box','beam','<lambda>','stick'): names.append(n)
        f=f.f_back
    C['/'.join(names[:2])]+=len(pts)-2
    return of(self,pts,band,*a,**k)
L.M.face=face
for k in sys.argv[sys.argv.index('--')+1:]:
    C.clear(); houses.make(k); print('PIECE',k,sum(C.values()),C.most_common(14))
