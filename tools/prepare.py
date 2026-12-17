#!/usr/bin/env python3
"""Build a closed, deterministic bank from explicitly supplied, pinned recordings."""
import argparse, csv, hashlib, io, math, pathlib, struct, subprocess, tarfile, zipfile
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt, correlate, correlation_lags
from concurrent.futures import ThreadPoolExecutor

FELT = "d460f7d58249acbcc53c4be82e66ca920e914e43db27a398794dd52605e612a9"
YAMAHA = "58750eb1366761e187f71ddb9b932355ea894d28ec4331e74ab8acb44c819936"
RATE = 32000
NAMES = ["piano/p", "mezzo/m", "forte/f"]

def verify(path, expect):
    with open(path, 'rb') as f:
        if hashlib.file_digest(f, 'sha256').hexdigest() != expect:
            raise ValueError(f"{path}: wrong source revision")

def waveform(raw):
    sr, x = wavfile.read(io.BytesIO(raw))
    if x.dtype != np.int16 or x.shape[1] != 2:
        raise ValueError("unrecognized channels or depth")
    return sr, x.astype(np.float64) / 32768

def db(x):
    return float(10*np.log10(1e-14+np.mean(x*x)))

def tune(x, key):
    # Strongest first partials, with log parabolic peak interpolation.
    # In the bottom octave the second partial is a safer pitch cue.
    hz=440*2**((key-69)/12)
    n=2**18
    w=x[:96000]
    power=np.abs(np.fft.rfft(w*np.hanning(len(w))[:,None], n=n, axis=0)).sum(axis=1)
    harmonic=2 if key < 36 else 1
    mid=hz*n/48000*harmonic
    a,b=int(mid*.958),int(mid*1.044)+1
    ix=a+np.argmax(power[a:b])
    l,c,r=np.log(power[ix-1:ix+2]+1e-9)
    d=0.5*(l-r)/(l-2*c+r)
    cents=1200*math.log2((ix+d)/mid)
    # A gentle concert stretch around A4, retaining natural string beating.
    target=-10*(max(0,49-key)/28)**2+15*(max(0,key-77)/31)**2
    return float(np.clip(cents-target,-65,65))

def encode(sr, x, quality):
    peak=np.max(np.abs(x))
    if peak < 1e-6: raise ValueError('silent source')
    x=x*(.805/peak)
    return subprocess.run(['ffmpeg','-hide_banner','-nostdin','-v','error','-f','f32le',
            '-ar',str(sr),'-ac','2','-i','pipe:0','-ar',str(RATE),'-c:a','libvorbis',
            '-threads','1','-q:a',str(quality),'-fflags','+bitexact','-flags:a','+bitexact',
            '-map_metadata','-1','-f','ogg','pipe:1'],input=x.astype('<f4').tobytes(),
            stdout=subprocess.PIPE,check=True).stdout,.805/peak

def prepare_note(key):
    length=int(48000*np.interp(key,[21,36,54,69,82,99,108],[15.,14.,11.,9.,7.,4.8,4.2]))
    hz=440*2**((key-69)/12)
    # Trim only excess lead-in. Preserve up to 5 ms of mechanical attack.
    hp=butter(2,min(42,.55*hz),fs=48000,btype='high',output='sos')
    rows=[]
    for stem in NAMES:
        name=stem+str(key)+'.wav'
        with zipfile.ZipFile(args.felt) as f: sr,x=waveform(f.read(name))
        if sr!=48000: raise ValueError(name)
        x=sosfilt(hp,x[:length+3000],axis=0)
        e=np.mean(x[:48000].reshape(-1,48,2)**2,axis=(1,2))
        start=max(0,int(np.argmax(e>max(1e-10,e.max()*.0007)))-5)*48
        y=x[start:start+length]
        cents=tune(y,key)
        rows.append((name,y,cents,start))
    reference=rows[1][1][:8400].mean(axis=1)
    result=[]
    for layer,(name,x,cents,start) in enumerate(rows):
        if layer!=1:
            # Align attacks across dynamic layers without cancelling the fundamental.
            sig=x[:8400].mean(axis=1)
            corr=correlate(sig,reference,method='fft')
            lag=correlation_lags(len(sig),len(reference))
            mask=np.abs(lag)<min(290,1.3*48000/hz)
            d=int(lag[mask][np.argmax(corr[mask])])
            if d>0: x=x[d:]
            else: x=np.pad(x,((-d,0),(0,0)))
            start+=d
        x[:96]*=np.sin(np.linspace(0,np.pi/2,96))[:,None]**2
        fade=min(len(x)//3,105600)
        x[-fade:]*=np.cos(np.linspace(0,np.pi/2,fade))[:,None]**2
        # Balance perceptual attack levels across the keyboard without crushing dynamics.
        level=db(x[:15360])
        target=np.interp(key,[21,39,58,68,85,108],[-21.,-18.,-18.,-19.,-23.,-29.])
        ogg,gain=encode(sr,x,args.quality)
        result.append((name,ogg,10**((target-level)*.87/20)/gain,cents,start,len(x)/sr,level))
    return result

def mechanism(src):
    name,raw=src
    sr,x=waveform(raw)
    length=int(.42*sr) if name.startswith('rel') else int(.84*sr)
    x=sosfilt(butter(2,62,fs=sr,btype='high',output='sos'),x[:length],axis=0)
    x[-3000:]*=np.cos(np.linspace(0,np.pi/2,3000))[:,None]**2
    level=db(x[:int(.12*sr)])
    ogg,gain=encode(sr,x,2)
    return (name,ogg,min(.45,10**((-27-level)/20)/gain),0,0,len(x)/sr,level)

def main():
    verify(args.felt,FELT)
    verify(args.salamander,YAMAHA)
    files=['rel%d.wav'%i for i in range(1,89)]+['pedal%s%d.wav'%(u,i) for u in 'DU' for i in (1,2)]
    mechanical={}
    with tarfile.open(args.salamander,'r|xz') as src:
        for m in src:
            name=pathlib.PurePosixPath(m.name).name
            if name in files and m.isfile() and m.size<2000000:
                mechanical[name]=src.extractfile(m).read()
    assert len(mechanical)==92
    with ThreadPoolExecutor(max_workers=3) as pool:
        rows=[]
        for i,rs in enumerate(pool.map(prepare_note,range(21,109))):
            rows.extend(rs)
            if i%10==0: print('key',21+i,'bytes',sum(len(r[1]) for r in rows),flush=True)
        rows.extend(pool.map(mechanism,[(fn,mechanical[fn]) for fn in files]))
    assert len(rows)==356
    with open(args.out,'wb') as bank, open(str(args.out)+'.csv','w',newline='') as report:
        bank.write(struct.pack('<4sII',b'ADG1',RATE,len(rows)))
        w=csv.writer(report,lineterminator='\n')
        w.writerow(('take','bytes','trim_frames','seconds','level_db','gain','pitch_offset_cents'))
        for name,ogg,gain,cents,start,sec,rms in rows:
            bank.write(struct.pack('<Iff',len(ogg),gain,cents))
            bank.write(ogg)
            w.writerow([name,len(ogg),start,round(sec,4),round(rms,3),round(gain,6),round(cents,3)])
        print('size',bank.tell())
        if bank.tell()>31*1024**2: raise SystemExit('bank too large for plug-in manifest budget')
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('felt',type=pathlib.Path)
    p.add_argument('salamander',type=pathlib.Path)
    p.add_argument('out',type=pathlib.Path)
    p.add_argument('--quality',type=float,default=4)
    args=p.parse_args()
    main()
