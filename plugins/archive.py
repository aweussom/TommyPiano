"""Run as python -B -m plugins.archive from the project root after signing."""
from plugins.verify import *

def publish(platform):
    folder=PUBLIC/platform
    lic=folder/'Licenses'
    lic.mkdir(exist_ok=True)
    windows=platform=='Windows'
    shutil.copyfile(Path('plugins')/(platform+'.txt'),folder/'README.txt')
    for src,dst in [('clap/LICENSE','CLAP.txt'),('pluginterfaces/LICENSE.txt','VST3.txt')]:
        shutil.copyfile(Path('plugins/vendor')/src,lic/dst)
    if windows:
        shutil.copyfile(OUT/'studio/Resonant Grand.exe',folder/'Resonant Grand.exe')
        files=[folder/'Resonant Grand.exe',folder/'Resonant Grand.clap',folder/'Resonant Grand.vst3/Contents/x86_64-win/Resonant Grand.vst3']
    else:
        files=[]
        for kind,suffix in FORMATS.items():
            verify(kind)
            files.extend(f for f in (folder/(NAME+'.'+suffix)).rglob('*') if f.is_file())
        for part in ['libcxx','libcxxabi','libunwind']:
            shutil.copyfile(SDK/'ziglang/lib'/part/'LICENSE.TXT',lic/(part+'.txt'))
        shutil.copyfile(SDK/'ziglang/LICENSE',lic/'Zig.txt')
        checker=folder/'Check.command'
        checker.write_bytes(Path('plugins/mac/Check.command').read_bytes().replace(b'\r\n',b'\n'))
        files.append(checker)
    shutil.copyfile('LICENSE',folder/'LICENSE')
    shutil.copyfile('plugins/Workshop.txt',folder/'Workshop.txt')
    files.extend([folder/'README.txt',folder/'Workshop.txt',folder/'LICENSE',*sorted(lic.glob('*.txt'))])
    archive=PUBLIC/('Resonant-Grand-v12-'+platform+'.zip')
    with zipfile.ZipFile(archive,'w') as z:
        for f in files:
            meta=zipfile.ZipInfo.from_file(f,f.relative_to(folder).as_posix())
            meta.create_system=3
            mode=0o100755 if f.parent.name=='MacOS' or f.suffix=='.command' else 0o100644
            meta.external_attr=mode<<16
            z.writestr(meta,f.read_bytes(),compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
        for f in files:
            meta=z.getinfo(f.relative_to(folder).as_posix())
            assert z.read(meta)==f.read_bytes()
            if f.parent.name=='MacOS' or f.suffix=='.command':assert (meta.external_attr>>16)&0o111==0o111
    print(archive.name,archive.stat().st_size,'bytes',len(files),'files')
    return sha(archive.read_bytes()).hex()+'  '+archive.name

if __name__=='__main__':
    sums=[publish(platform) for platform in ['Windows','macOS']]
    (PUBLIC/'SHA256SUMS.txt').write_bytes(('\n'.join(sums)+'\n').encode())
