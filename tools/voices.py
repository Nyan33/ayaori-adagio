#!/usr/bin/env python3
"""Regenerate Adagio AYP3 presets and verify bit-identical recall with SDK 2.2.
Only use local binaries built from the reviewed checkout. Not a package scanner.
"""
from pathlib import Path
import argparse, shutil, tempfile, subprocess, hashlib, json
root = Path(__file__).resolve().parents[1]
# Tone, touch, release, action, space, stereo width, level, damper position.
voices = {
    'Low Tide': (.36,.51,.5,.215,.44,.74,.72,0),
    'Felt Letters': (.14,.68,.45,.53,.10,.46,.79,0),
    'Window Seat': (.39,.57,.32,.15,.06,.64,.78,0),
    'Scarlet Lake': (.63,.54,.73,.11,.67,.95,.66,.19),
    'After Hours': (.27,.56,.58,.34,.36,.25,.76,.13),
    'Glass Etude': (.86,.34,.25,.21,.23,.80,.71,0),
}
def main():
    if not __debug__: raise RuntimeError("Run with assertions enabled")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sdk_cli',type=Path)
    parser.add_argument('local_bundle',type=Path)
    parser.add_argument('trim_bundle',type=Path)
    parser.add_argument('--write',action='store_true',help='write our repository fixtures')
    args=parser.parse_args()
    def pin(bundle):
        return Path(str(bundle)+'.sha256').read_text().strip()
    cli=args.sdk_cli.resolve()
    factory=root/'Presets'
    if args.write: factory.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        w=Path(work)
        pkg=w/'Adagio.ayplug'
        shutil.copytree(args.local_bundle,pkg)
        assert json.loads((pkg/'manifest.json').read_text())['id']=='org.ayaori.adagio'
        cmd=[cli,'render',pkg,pin(args.local_bundle),args.trim_bundle.resolve(),pin(args.trim_bundle)]
        generated=w/'Adagio.ayplug.data/org.ayaori.adagio/Presets'
        hashes=set()
        for name,values in voices.items():
            name+='.aypreset'
            a=w/(name+'.wav'); b=w/(name+'.recall.wav')
            controls=[v for i,n in enumerate(values) for v in ['--set','source',str(5101+i),str(n)]]
            subprocess.run([*cmd,a,*controls,'--save-preset','source',name],check=True,stdout=subprocess.DEVNULL)
            data=(generated/name).read_bytes()
            if args.write: (factory/name).write_bytes(data)
            assert (factory/name).read_bytes()==data
            dest=pkg/'Presets'/name
            dest.parent.mkdir(exist_ok=True);shutil.copyfile(factory/name,dest)
            subprocess.run([*cmd,b,'--load-factory','source',name],check=True,stdout=subprocess.DEVNULL)
            assert a.read_bytes()==b.read_bytes()
            digest=hashlib.sha256(a.read_bytes()).hexdigest()
            hashes.add(digest)
            print(name,digest,flush=True)
        assert len(hashes)==len(voices)
if __name__=='__main__':main()
