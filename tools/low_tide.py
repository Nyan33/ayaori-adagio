#!/usr/bin/env python3
"""Low Tide, an original eight-bar Adagio performance. No other sound sources.
Use: python3 tools/low_tide.py build/tests/adagio_audio build/Adagio.ayplug/Adagio.so out.wav
"""
import argparse, pathlib, tempfile, subprocess, random, struct, wave, array, sys, math
RATE=48000
random.seed(575)
p=argparse.ArgumentParser()
p.add_argument('host')
p.add_argument('processor')
p.add_argument('wav',type=pathlib.Path)
args=p.parse_args()
events=[]
def param(t,id,val): events.append(('p',round(t*RATE),id,val,0))
for i,val in enumerate([.36,.51,.5,.215,.44,.74,.72,0]):
    param(0,5101+i,val)
def hit(t,key,vel,length):
    ident=len(events)+1
    t+=random.uniform(-.009,.009)
    events.append(('n',round(t*RATE),ident,key,round(vel*random.uniform(.977,1.023),4)))
    events.append(('r',round((t+length)*RATE),ident,key,0))
# Left hand: open tenth / contrary moving inner voice; RH: start almost alone.
bars=[
    (.81, (38,45,54,61), [(0,69,1.28,.47),(1.43,73,.40,.45),(2.03,76,1.65,.58),(3.48,74,.32,.4)]),
    (.78, (35,42,50,57), [(0,73,.90,.48),(1,69,.85,.39),(2.42,66,1.23,.38)]),
    (.73, (31,38,47,54), [(0,62,.91,.35),(.95,66,.31,.40),(1.46,69,1.23,.54),(2.99,73,.50,.40),(3.53,71,.34,.43)]),
    (.76, (33,40,47,55), [(0,69,1.34,.46),(1.95,64,.55,.42),(2.58,67,.61,.41),(3.12,66,.34,.38),(3.54,64,.40,.33)]),
    (.72, (30,37,45,50), [(0,62,.98,.46),(.94,69,.30,.56),(1.45,73,.41,.62),(1.99,76,1.0,.73),(2.98,81,.87,.79)]),
    (.72, (31,38,47,54), [(0,78,1.46,.75),(1.46,76,.43,.65),(2,74,.90,.58),(3,71,.43,.53),(3.49,69,.46,.48)]),
    (.78, (28,35,43,50), [(0,66,1.2,.52),(1.43,64,.45,.44),(2,69,.38,.55),(2.49,66,.36,.48),(3.10,64,.78,.42)]),
    (.89, (38,45,54,61), [(0,62,1.65,.46),(1.51,64,.41,.35),(2.08,69,2.1,.42),(2.60,73,1.55,.29),(3.36,74,1.18,.32)])
]
t=.125
for i,(beat,lh,rh) in enumerate(bars):
    amp=[.8,.74,.89,.83,1.1,1.05,.86,.75][i]
    param(t+.055,5108,.89)
    for k,tick,vel,dur in zip(lh,[0,.51,1.01,1.59],[.47,.36,.33,.31],[1.56,1.22,1.08,.88]):
        hit(t+beat*tick,k,vel*amp,beat*dur)
    if i not in (0,7):
        hit(t+2.06*beat,lh[1],.32*amp,.71*beat)
        hit(t+2.54*beat,lh[2],.29*amp,.81*beat)
        if i in (4,5):hit(t+3.09*beat,lh[3],.38*amp,.56*beat)
    for tick,key,length,vel in rh:
        hit(t+beat*tick,key,vel,beat*length)
    if i in (4,5):
        hit(t+1.98*beat,rh[3][1]-12,.31,.81*beat)
    if i==6:
        param(t+1.92*beat,5108,0)
        hit(t+1.99*beat,33,.43,1.23*beat)
        param(t+2.08*beat,5108,.84)
    t+=4*beat
    param(t+(.99 if i==7 else -.037),5108,0)
length=round((t+4.3)*RATE)
with tempfile.TemporaryDirectory() as td:
    score=pathlib.Path(td)/'events'
    raw=pathlib.Path(td)/'stereo.f32'
    score.write_text(str(length)+'\n'+'\n'.join(' '.join(map(str,row)) for row in events))
    subprocess.run([args.host,args.processor,str(score),str(raw)],check=True)
    s=array.array('f',raw.read_bytes())
    assert len(s)==2*length and all(math.isfinite(x) for x in s)
    gain=.837/max(map(abs,s))
    print('peak gain dB:',round(20*math.log10(gain),3))
    # Only common gain, 24-bit TPDF dither and an inaudible tail fade after ring-out.
    out=bytearray()
    for i,x in enumerate(s):
        fade=min(1.,(len(s)-i)/(.48*RATE))
        n=round(x*gain*fade*8388607+random.random()-random.random())
        out.extend(n.to_bytes(3,'little',signed=True))
    with wave.open(str(args.wav),'wb') as wav:
        wav.setnchannels(2);wav.setsampwidth(3);wav.setframerate(RATE);wav.writeframes(out)
