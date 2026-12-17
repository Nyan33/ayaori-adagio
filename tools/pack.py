#!/usr/bin/env python3
"""Package reviewed native outputs and installed factory data, not a source tree."""
import hashlib, json, pathlib, re, sys, zipfile
from voices import voices
P=pathlib.Path
root=P(__file__).resolve().parents[1]
def pin(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def require(test,reason):
    if not test: raise ValueError(reason)
def package(pkg,output):
    require(pkg.name=='Adagio.ayplug' and not pkg.is_symlink(),'Unexpected bundle')
    manifest=json.loads((pkg/'manifest.json').read_text('utf-8'))
    editor=json.loads((pkg/'editor.json').read_text('utf-8'))
    require(manifest['id']==editor['id']=='org.ayaori.adagio','Wrong plugin')
    require(manifest['abi']==2 and editor['abi']==1 and editor['processorSha256']==manifest['sha256'],'Mismatched editor')
    require(re.fullmatch(r'(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){2}',manifest['version']) and manifest['role']=='instrument','Unexpected version or role')
    ext={'linux-x86_64':'.so','windows-x86_64':'.dll'}[manifest['target']]
    files=[pkg/'manifest.json',pkg/'editor.json']
    for stem,record in [('Adagio',manifest),('AdagioEditor',editor)]:
        module=pkg/(stem+ext)
        require(record['module']==module.name and 0<module.stat().st_size<=33554432 and pin(module)==record['sha256'],'Unverified '+stem)
        files.append(module)
    for name in voices:
        p=pkg/'Presets'/(name+'.aypreset')
        content=p.read_bytes()
        require(content== (root/'Presets'/p.name).read_bytes() and content.startswith(b'AYP3') and
                hashlib.sha256(content[:-64]).hexdigest().encode()==content[-64:],'Bad preset: '+name)
        files.append(p)
    require(not any(f.is_symlink() or not f.resolve().is_relative_to(pkg.resolve()) for f in files),'Bundle escapes package')
    target=output/('Adagio-'+manifest['version']+'-'+manifest['target']+'.zip')
    output.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(target,'x',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for p in files:z.write(p,p.relative_to(pkg.parent).as_posix())
        for name in ('INSTALL.txt','CREDITS.md','COPYRIGHT.md','LICENSE','LICENSES/GPL-3.0-only.txt',
                     'LICENSES/CC-BY-3.0.txt','LICENSES/CC-BY-SA-4.0.txt'):
            z.write(root/name,name)
    with zipfile.ZipFile(target) as z:
        require(z.testzip() is None and len(z.namelist())==17,'ZIP verification failed')
    print(target.name,pin(target))
if __name__=='__main__': package(P(sys.argv[1]),P(sys.argv[2]))
