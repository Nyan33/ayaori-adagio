#!/usr/bin/env python3
"""Replay one original MIDI fixture through two trusted AyPlug binaries.

Dependencies: Python 3.11+, NumPy and FFmpeg. Use preapproved local builds.
The demo uses format-0 MIDI, 1000 PPQ, 60 BPM (one tick per ms); the CC64
position is mapped to Adagio's parameter 5108, not to an undocumented ABI.
No limiter, EQ, reverb, editing or independent per-note leveling applied.
"""
import argparse, hashlib, json, pathlib, re, struct, subprocess, tempfile, wave
import numpy as np

RATE=48000
TAIL_MS=22100
P=pathlib.Path

def var(i):
    ret=bytearray([i&127])
    while i>=128:
        i>>=7;ret.append(128|(i&127))
    return bytes(reversed(ret))

def midi():
    events=[]
    def note(ms,key,vel,length):events.extend([(ms,bytes([0x90,key,vel])),(ms+length,bytes([0x80,key,0]))])
    def pedal(ms,value):events.append((ms,bytes([0xb0,64,value])))
    # Same key twice at different dynamics, without pedal or backing.
    note(250,60,30,480);note(1150,60,61,420);note(2090,60,93,430)
    # A quiet, syncopated original response; partial lowering and catching
    # are in the MIDI and not applied to one version only.
    v=[(45,52,60,64),(43,50,59,62),(41,48,57,60),(40,47,55,59),
       (45,52,59,64),(48,55,62,69),(41,53,60,64),(45,52,60,71)]
    for bar, keys in enumerate(v):
        start=3320+1820*bar
        note(start,keys[0],43+bar%3*7,945)
        note(start+168,keys[1],52,396)
        note(start+493,keys[2],38+bar%4*10,450)
        note(start+718,keys[3],64+bar%3*5,780)
        if bar in [1,2,4,5,7]:note(start+1054,keys[-1]+12,42+bar%3*4,556)
        note(start+1259,keys[1],36,372)
        pedal(start+86,92 if bar not in [1,4] else 54)
        pedal(start+1432,44 if bar%2==0 else 0)
        pedal(start+1676,0)
    b=bytearray(b'\x00\xff\x51\x03\x0f\x42\x40')
    prev=0
    for ms,e in sorted(events,key=lambda e:e[0]):
        b+=var(ms-prev)+e;prev=ms
    b+=var(TAIL_MS-prev)+b'\xff\x2f\x00'
    return b'MThd'+struct.pack('>IHHH',6,0,1,1000)+b'MTrk'+struct.pack('>I',len(b))+b

def timeline(blob, dry=False):
    if blob[:22]!=b'MThd'+struct.pack('>IHHH',6,0,1,1000)+b'MTrk'+struct.pack('>I',len(blob)-22) or blob[22:29]!=b'\x00\xff\x51\x03\x0f\x42\x40':
        raise ValueError('Not our original MIDI fixture')
    i=29;t=0;ident=0;down={};events=[]
    # Defaults except leave dry recordings identical in gain/tone/mechanics.
    if dry:events.extend(['p 0 5104 0 0','p 0 5105 0 0'])
    while i<len(blob):
        length=0
        while True:
            x=blob[i];i+=1;length=(length<<7)|(x&127)
            if x<128:break
        t+=length*48
        kind,n,v=blob[i:i+3];i+=3
        if kind==255 and n==47 and v==0 and i==len(blob):break
        if kind==0x90 and v>0:
            ident+=1;down[n]=ident;events.append(f'n {t} {ident} {n} {v/127:.9f}')
        elif kind==0x80:events.append(f'r {t} {down.pop(n)} 0 0')
        elif kind==0xb0 and n==64:events.append(f'p {t} 5108 {v/127:.9f} 0')
        else:raise ValueError('Invalid event in test MIDI')
    if down or t!=TAIL_MS*48:raise ValueError('Incomplete score')
    return str(t)+'\n'+'\n'.join(events)+'\n'

def native(host,module,score,work,stem):
    path=work/(stem+'.f32')
    subprocess.run([host,module,score,path],check=True)
    data=np.fromfile(path,dtype='<f4').reshape(-1,2)
    if not np.all(np.isfinite(data)):raise ValueError('Nonfinite output')
    return data

def measure(x):
    args=['ffmpeg','-hide_banner','-nostats','-f','f32le','-ar',str(RATE),'-ac','2','-i','pipe:0',
          '-af','ebur128=peak=true','-f','null','-']
    log=subprocess.run(args,input=x.astype('<f4').tobytes(),capture_output=True,check=True).stderr.decode()
    return tuple(float(re.search(s,log.rsplit('Summary:',1)[-1])[1]) for s in [r'I:\s+(-?[0-9.]+) LUFS',r'Peak:\s+(-?[0-9.]+) dBFS'])

def wav(path,x):
    if np.max(np.abs(x))>=1:raise ValueError('Unsafe level')
    code=np.rint(x*(2**23-1)).astype('<i4').view('u1').reshape(-1,4)[:,:3]
    with wave.open(str(path),'wb') as out:
        out.setnchannels(2);out.setsampwidth(3);out.setframerate(RATE);out.writeframes(code.tobytes())
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ['host','before','after','output']:p.add_argument(name,type=P)
    p.add_argument('--target',type=float,default=-20); args=p.parse_args()
    args.output.mkdir(parents=True,exist_ok=False)
    score=midi()
    (args.output/'Adagio-Same-Room.mid').write_bytes(score)
    report={'midi':sha(args.output/'Adagio-Same-Room.mid'),'engines':{}}
    with tempfile.TemporaryDirectory() as temp:
        w=P(temp); t=w/'fixture.txt';t.write_text(timeline(score))
        both=[]
        for name,module in zip(['Before','After'],[args.before,args.after]):
            x=native(args.host.resolve(),module.resolve(),t,w,name)
            if len(x)!=TAIL_MS*48:raise ValueError('Incorrect render length')
            lufs,peak=measure(x);both.append((name,module,x,lufs,peak))
        target=min([args.target]+[l-p-2.0 for _,_,x,l,p in both])
        for name,module,x,l,p in both:
            gain=10**((target-l)/20);matched=x.astype('f8')*gain
            ll,pp=measure(matched)
            if abs(ll-target)>.15 or pp>=-1.6:raise ValueError('Matching failed')
            wav(args.output/('Adagio-'+name+'.wav'),matched)
            report['engines'][name]={'sha256':sha(module),'raw_lufs':l,'raw_dbtp':p,'applied_db':target-l,'matched_lufs':ll,'matched_dbtp':pp}
        report['target_lufs']=target
        if abs(report['engines']['Before']['matched_lufs']-report['engines']['After']['matched_lufs'])>.1:
            raise ValueError('A/B not level matched')
        (args.output/'comparison.json').write_text(json.dumps(report,indent=2)+'\n')
