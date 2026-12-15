"""Generate original mono game cues with a ratchet, cable whine and closing latch."""
from math import sin,exp,pi,tanh
from pathlib import Path
from random import Random
import struct,wave
out=Path(__file__).resolve().parents[3]/'Saved/GrappleArt'
out.mkdir(parents=True,exist_ok=True)
rng=Random(708)
hz=48000
for name,duration in [('Reel',.48),('Land',.29)]:
    result=[]
    prev=0
    phase=0
    for i in range(round(hz*duration)):
        t=i/hz
        z=t/duration
        noise=rng.uniform(-1,1)
        high=noise-prev
        prev=noise
        if name=='Reel':
            phase+=2*pi*(380+960*sin(pi*z)**.7)/hz
            tick=(t*24+24*t*t)%1
            env=sin(pi*z)**.55
            v=env*(.16*sin(phase)+.055*sin(phase*2.013)+.09*high+.4*exp(-9*tick)*high)
            v+=exp(-46*t)*(.53*high+.62*sin(2*pi*t*187))
            if t>.068:v+=exp(-56*(t-.068))*.24*(high+sin(2*pi*t*1800))
        else:
            v=.7*exp(-23*t)*sin(2*pi*t*(148-200*t))+.45*high*exp(-44*t)
            for age in [t-.014,t-.063]:
                if age>0:v+=exp(-35*age)*(.35*high+.2*sin(2*pi*730*age)+.17*sin(2*pi*1250*age))
        result.append(tanh(v)*min(1,t*900,(duration-t)*100))
    gain=26500/max(map(abs,result))
    with wave.open(str(out/('S_Grapple_'+name+'.wav')),'wb') as w:
        w.setparams((1,2,hz,0,'NONE','not compressed'))
        w.writeframes(struct.pack('<%dh'%len(result),*[round(gain*x) for x in result]))
