"""Original two-cue score for SaveHub. Run from the project root."""
import array, math, random, wave, sys
from math import sin, exp, pi
from pathlib import Path
def init(rate,seconds):
    global r,n,a
    r=rate
    n=int(seconds*r)
    a=[0.]*n
def note(start,midi,duration,volume,kind='keys',cycle=True):
    freq=440*2**((midi-69)/12)
    step=2*pi*freq/r
    off=round(r*start)
    attack={'bell':.004,'keys':.011,'bass':.024,'pad':.16}[kind]
    for j in range(round(duration*r)):
        t=j/r
        if not cycle and off+j>=n:break
        ph=j*step
        if kind=='bell':
            y=(sin(ph+.63*exp(-8*t)*sin(2*ph))+.17*sin(3.005*ph)*exp(-6*t)+.05*sin(5*ph)*exp(-14*t))*exp(-3.3*t)
        elif kind=='bass':y=(sin(ph)+.26*sin(2*ph)+.07*sin(3*ph))*exp(-1.8*t)
        elif kind=='pad':y=(sin(ph)+.45*sin(1.003*ph)+.11*sin(2*ph))*exp(-.85*t)
        else:y=(sin(ph+.49*exp(-6*t)*sin(ph))+.18*sin(2.001*ph)*exp(-3*t)+.06*sin(4*ph)*exp(-13*t))*exp(-2.8*t)
        a[(off+j)%n]+=volume*y*min(1,t/attack)*min(1,(duration-t)/.14)
def write(path,stereo=False):
    dry=a[:]
    for delay,amount in [(0.166,.13),(.304,.088),(.5625,.09),(.75,.046)]:
        lag=round(delay*r)
        for i in range(0 if not stereo else lag,n):
            a[i]+=amount*dry[i-lag]
    if stereo:
        for i in range(n-round(.16*r),n):a[i]*=(n-i)/(.16*r)
    gain=.77/max(map(abs,a))
    out=array.array('h')
    for i,x in enumerate(a):
        v=round(32767*gain*x)
        out.append(v)
        if stereo:out.append(round(32767*gain*(x*.87+(.13*a[i-9] if i>9 else 0))))
    if sys.byteorder!='little':out.byteswap()
    with wave.open(str(Path('assets')/path),'wb') as f:
        f.setparams((2 if stereo else 1,2,r,0,'NONE',''))
        f.writeframes(out.tobytes())
init(44100,2.4)
for t,m,v in [(0,74,.54),(.115,78,.53),(.235,81,.49),(.47,88,.6),(.72,86,.65)]:
    note(t,m,1.56,v,'bell',False)
for m in (50,57,61,66):note(.47,m,1.75,.2,'keys',False)
write('home.wav',True)
init(22050,24)
beat=.75
rng=random.Random(826)
bars=[(38,[57,61,64,66]),(37,[56,59,64,68]),(35,[54,57,62,66]),(40,[56,59,62,66]),
      (38,[57,61,64,66]),(42,[57,61,64,69]),(35,[54,57,61,64]),(33,[55,59,62,64])]
mel=[[(0,74),(.5,78),(1,81),(2,76),(3.5,73)],[(.5,71),(1.5,68),(2.75,69)],
     [(0,74),(.75,73),(1.5,69),(2.5,66),(3,69)],[(.5,71),(1.5,76),(3,73)],
     [(0,74),(.5,78),(1,81),(2,83),(2.75,81),(3.5,76)],[(.5,73),(1,69),(2.5,76),(3,78)],
     [(0,74),(1,69),(1.5,71),(2.5,73),(3.25,71)],[(0,69),(1.5,64),(2,68),(2.5,69)]]
for i,(bass,chord) in enumerate(bars):
    t=i*3
    for j,m in enumerate(chord):
        note(t+j*.018,m,3.4,.054,'pad')
        note(t+[0,.5,1.5,2.5][j]*beat,m,1.4,.094,'keys')
    note(t,bass,1.94,.32,'bass')
    note(t+2.5*beat,bass+7,.84,.16,'bass')
    for j,(b,m) in enumerate(mel[i]):
        note(t+b*beat,m,1.7,.26 if j==0 else .215,'keys')
        if j==0 or b==1:note(t+b*beat,m+12,1.35,.064,'bell')
    for b in [0,2.5]:
        for j in range(r//4):
            x=j/r
            a[(round((t+b*beat)*r)+j)%n]+=.13*exp(-22*x)*sin(2*pi*(56*x+1.3*(1-exp(-42*x))))*min(1,350*x)
    for b in [.5,1,1.5,2.5,3,3.5]:
        prev=0
        for j in range(r//12):
            z=rng.uniform(-1,1)
            a[(round((t+b*beat)*r)+j)%n]+=(z-prev)*exp(-68*j/r)*(.026 if b in [1,3] else .011)
            prev=z
write('menu.wav')
