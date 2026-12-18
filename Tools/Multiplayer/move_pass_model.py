"""Model of one movement pass of the host (FRTSNetMoveSender::PreparePass / SendNextBatch / FinishPass and
RunPassesTogether, RTSNetMoveSender_Pass.cpp; step 4 slice 5), statement for statement, without the wire.
It prints the numbers the unit tests RTS.Net.State.MoveSchedule.* assert (RTSNetMoveScheduleTests.cpp):
  t1  OldestFirst : 200 units, the even rows due first and nothing sent, then all due and one batch a pass
  t2  WatchedFirst: every second unit on the client's screen, all always due, one batch a pass
  t4  UnseenStretch: 100 watched and 100 unseen units, all always due, 50 ms a pass, one batch every 4th pass:
                    the watched wait about 0.4 s, so the unseen are held back 2 x that and not 0.5 s
  t3  EvenStretch : 60 vehicles and 300 soldiers, all always due, one batch a pass for both senders together,
                    at 16 ms and at 50 ms a pass (the test runs 50 ms)
A sink that takes N batches a pass stands for the budget. Run: python move_pass_model.py
move_schedule_model.py is the other model: waits under a byte budget, old ring rule against this rule.
"""
MAX_PAUSE=1.0
SLACK=0.1
FRAME=0.016; GRACE=0.5; GRACE_WAITS=2.0; MAX_GRACE=2.0; PER_BATCH=59
def unseen_grace(watched_wait): return min(max(GRACE_WAITS*watched_wait,GRACE),MAX_GRACE)
class Sender:
    def __init__(s,n,watched=None):
        s.paused_at=[None]*n
        s.n=n; s.next_start=0; s.waiting=[False]*n; s.since=[0.0]*n; s.owed=[False]*n
        s.watched=watched or [True]*n; s.last_short=False; s.grace=GRACE; s.pass_watched_wait=0.0
        s.stats=dict(short=0,deferred=0,ordered=0,left=0); s.longest_wait={True:0.0,False:0.0}; s.longest_unsent={True:0.0,False:0.0}
    def prepare(s,now):
        s.cands=[]; s.order=[]; s.next=0
        s.start=s.next_start % s.n
        waited=False; hw=False; hu=False; s.pass_watched_wait=0.0
        for step in range(s.n):
            r=(s.start+step)%s.n
            if not s.owed[r]:
                if s.waiting[r]:
                    s.paused_at[r]=now
                    s.waiting[r]=False
                continue
            paused=s.paused_at[r]
            resume=s.waiting[r] or (paused is not None and 0<=now-paused<=MAX_PAUSE)
            s.since[r]=min(now,s.since[r]) if resume else now
            s.waiting[r]=True
            s.paused_at[r]=None
            waited = waited or s.since[r]<now
            w=s.watched[r]
            key=s.since[r]+(0 if w else s.grace)
            if w: s.pass_watched_wait=max(s.pass_watched_wait,now-s.since[r])
            s.cands.append((r,key,s.since[r],w)); s.order.append(len(s.cands)-1)
            hw=hw or w; hu=hu or not w
        if len(s.order)>=2 and (waited or (hw and hu)):
            s.stats['ordered']+=1
            s.order.sort(key=lambda i:(s.cands[i][1],i))
    def has(s): return s.next<len(s.order)
    def key(s): return s.cands[s.order[s.next]][1]
    def send(s,now,allow,maxkey=1e18):
        if not s.has(): return 'nothing',[]
        batch=[s.order[s.next]]
        for i in s.order[s.next+1:s.next+PER_BATCH]:
            if s.cands[i][1]>maxkey: break
            batch.append(i)
        if not allow(): return 'refused',[]
        s.next+=len(batch)
        out=[]
        for i in batch:
            r,key,since,w=s.cands[i]
            s.owed[r]=False; s.waiting[r]=False
            s.longest_wait[w]=max(s.longest_wait[w],now-since)
            out.append(r)
        return 'sent',out
    def finish(s,now):
        left=len(s.order)-s.next
        s.stats['left']=left
        if left<=0:
            s.last_short=False; s.next_start=s.start; return
        s.last_short=True; s.stats['short']+=1; s.stats['deferred']+=left
        s.next_start=s.cands[s.order[s.next]][0]
        for i in s.order[s.next:]:
            r,key,since,w=s.cands[i]
            s.longest_unsent[w]=max(s.longest_unsent[w],now-since)
def run_pass(s,now,nallowed):
    left=[nallowed]
    def allow():
        if left[0]==0: return False
        if left[0]>0: left[0]-=1
        return True
    s.grace=unseen_grace(s.pass_watched_wait)
    s.prepare(now); sent=[]
    while True:
        st,out=s.send(now,allow)
        if st!='sent': break
        sent+=out
    s.finish(now); return sent
def run_two(a,b,now,nallowed,first_on_tie):
    left=[nallowed]
    def allow():
        if left[0]==0: return False
        if left[0]>0: left[0]-=1
        return True
    a.grace=b.grace=unseen_grace(max(a.pass_watched_wait,b.pass_watched_wait))
    a.prepare(now); b.prepare(now); sent=[]
    while a.has() or b.has():
        second = not a.has()
        if a.has() and b.has():
            second = b.key()<a.key() or (b.key()==a.key() and not first_on_tie)
        x,o=(b,a) if second else (a,b)
        st,out=x.send(now,allow,o.key()+SLACK if o.has() else 1e18)
        if st=='refused': break
        sent+=[(second,r) for r in out]
    a.finish(now); b.finish(now); return sent

# Test 1
s=Sender(200); now=10.0+FRAME
for i in range(0,200,2): s.owed[i]=True
x=run_pass(s,now,0); print('t1 left',s.stats['left']); now+=FRAME
for i in range(1,200,2): s.owed[i]=True
x=run_pass(s,now,1); print('t1 batch1',x[:5],x[-3:],len(x)); now+=FRAME
y=run_pass(s,now,1); print('t1 batch2',y[:3],y[38:45],len(y)); print(s.stats, s.longest_wait[True]/FRAME)
# Test 2
import math
CONE=math.atan(math.hypot(math.tan(math.radians(30.0)),math.tan(math.radians(30.0))/(4.0/3.0)))+math.radians(8.0)
def is_watched(x,y):
    # FRTSNetMoveWatchRule: camera at the origin, looks along +Y, no near sphere.
    return y>0 and math.atan2(abs(x),y)<=CONE
def t2(across):
    """across: the units move 100 cm a pass across the view (+X), as the test did at first; else along it."""
    x=[0.0]*200; y=[500.0*(i+1)*(1 if i%2==0 else -1) for i in range(200)]
    s=Sender(200,[i%2==0 for i in range(200)]); now=10.0+FRAME; sends=[0]*200; first=[None]*200; allsent=[]; left_view={}
    for p in range(125):
        for i in range(200):
            if across: x[i]+=100.0
            else: y[i]+=100.0 if i%2==0 else -100.0
            s.watched[i]=is_watched(x[i],y[i])
            if i%2==0 and not s.watched[i]: left_view.setdefault(i,p)
        s.owed=[True]*200
        out=run_pass(s,now,1); allsent+=out
        for r in out:
            sends[r]+=1
            if first[r] is None: first[r]=p
        now+=FRAME
    name='t2 across the view' if across else 't2'
    print(name,'first100 all to even units',all(r%2==0 for r in allsent[:100]),'| even units that left the cone:',len(left_view),
          'unit 0 in pass',left_view.get(0))
    print(name,'fewest even (watched at the start)',min(sends[0::2]),'unseen min/max',min(sends[1::2]),max(sends[1::2]),
          'latest first unseen',max(first[1::2]),'| line 340 holds:',min(sends[0::2])>4*max(sends[1::2]))
    print(name,'longest watched/F',s.longest_wait[True]/FRAME,'unseen wait',s.longest_wait[False],'unsent',s.longest_unsent[False],'grace',s.grace)
t2(True)
t2(False)

def t3(frame,npass,warm):
    global FRAME
    FRAME=frame
    # Test 3
    a=Sender(60); b=Sender(300); now=10.0; last={}; gaps=[]; sends={}
    for p in range(npass):
        a.owed=[True]*60; b.owed=[True]*300
        out=run_two(a,b,now,1,p%2==0)
        for k in out:
            if k in last and p>=warm: gaps.append(p-last[k])
            last[k]=p; sends[k]=sends.get(k,0)+1
        now+=FRAME
    import collections
    print('t3 gaps',sorted(collections.Counter(gaps).items()),'sends',min(sends.values()),max(sends.values()),len(sends))
    va=[sends[k] for k in sends if not k[0]]; sb=[sends[k] for k in sends if k[0]]
    print('veh sends',min(va),max(va),'sol',min(sb),max(sb))
    return a,b
t3(0.016,200,20)
a,b=t3(0.05,200,20)
print(a.stats,b.stats,a.longest_wait,b.longest_wait)

# Test 4
FRAME=0.05
w=[i%2==0 for i in range(200)]
s=Sender(200,w); now=10.0+FRAME; sends=[0]*200; graces=[]
for p in range(400):
    s.owed=[True]*200
    for r in run_pass(s,now,1 if p%4==0 else 0): sends[r]+=1
    graces.append(s.grace); now+=FRAME
print('t4 watched sends',min(sends[0::2]),max(sends[0::2]),'unseen sends',min(sends[1::2]),max(sends[1::2]))
print('t4 longest watched wait %.3f unseen wait %.3f unsent %.3f grace max %.3f grace last %.3f'%(s.longest_wait[True],s.longest_wait[False],s.longest_unsent[False],max(graces),graces[-1]))

# Test 5: one unit repeatedly inside tolerance during a rotation.
s=Sender(8*PER_BATCH)
rotation=[]
for p in range(8):
    s.owed=[True]*s.n
    s.owed[-1]=p%3!=2
    rotation.extend(run_pass(s,10.0+p*0.016,1))
assert sorted(rotation)==list(range(s.n))
print('t5 intermittent row served in pass',1+rotation.index(s.n-1)//PER_BATCH)

# Repeated Nothing decisions cannot renew an expired claim.
s=Sender(1)
s.owed[0]=True
run_pass(s,0.0,0)
s.owed[0]=False
run_pass(s,0.1,0)
run_pass(s,1.0,0)
s.owed[0]=True
run_pass(s,1.2,0)
assert s.since[0]==1.2
