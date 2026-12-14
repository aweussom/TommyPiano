"""Reproducible, project-local Windows / macOS build of Resonant Grand."""
import sys, os, subprocess as sp, shutil, pathlib, hashlib, plistlib, zipfile, struct, concurrent.futures
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
os.chdir(ROOT)
CACHE=ROOT/'.cache'
TMP=ROOT/'.tmp'/'plugins'
OUT=ROOT/'build-plugins'
STUDIO=OUT/'studio'
MODEL=STUDIO/'generated'
PUBLIC=ROOT/'release'/'v12'
SDK=CACHE/'sdk'
ZIG=SDK/'ziglang'/'zig.exe'
for d in [CACHE,TMP,OUT,PUBLIC]:d.mkdir(parents=True,exist_ok=True)
# Keep user-installed Python modules visible when isolating the build caches.
if os.name=='nt' and 'APPDATA' in os.environ:
    os.environ.setdefault('PYTHONUSERBASE',str(Path(os.environ['APPDATA'])/'Python'))
for k in ['TEMP','TMP','TMPDIR']: os.environ[k]=str(TMP)
for k,v in dict(ZIG_GLOBAL_CACHE_DIR='zig-global', ZIG_LOCAL_CACHE_DIR='zig-local',
    CLANG_MODULE_CACHE_PATH='clang', XDG_CACHE_HOME='xdg', LOCALAPPDATA='local',APPDATA='roaming').items():
    os.environ[k]=str(CACHE/v)
CORE=['src/board.cpp','src/flight.cpp','src/piano.cpp','app/score.cpp','app/studio/music.cpp']
ARCHS=['win','aarch64','x86_64']
def invoke(args,log):
    with open(log,'wb') as out:
        r=sp.run(args,stdout=out,stderr=sp.STDOUT)
    if r.returncode:
        print(Path(log).read_text(errors='replace')[:2400],flush=True)
        raise RuntimeError(f'{log} failed ({r.returncode})')
def driver(arch):
    if arch=='win':
        # Match the Win64 aggregate copy limits in CMakeLists.txt.
        return ['g++','-mavx2','-mfma','-mmove-max=128','-mstore-max=128',
                '-DUNICODE','-D_UNICODE','-D_M_AMD64=100','-D_WIN32_WINNT=0x0601']
    return [str(ZIG),'c++','-target',arch+'-macos.13.0']+(['-mcpu=x86_64_v3'] if arch=='x86_64' else [])
def compile_unit(arch,src,tag=''):
    p=OUT/arch
    p.mkdir(parents=True,exist_ok=True)
    obj=p/(Path(src).stem+tag+'.o')
    cmd=driver(arch)+['-c',src,'-o',str(obj),'-Iinclude','-Iapp','-Iapp/studio','-Iplugins','-Iplugins/vendor','-I'+str(MODEL),
                        '-std=c++20','-O3','-DNDEBUG','-DGRAND_DETAILED=1','-fno-math-errno','-fvisibility=hidden','-fvisibility-inlines-hidden']
    if arch!='win':cmd+=['-fPIC','-fno-objc-arc'] if src.endswith('.mm') else ['-fPIC']
    if src.startswith('src/'):cmd+=['-fopenmp-simd']
    if tag:cmd+=['-DRG_'+tag.upper()+'=1']
    sig=hashlib.sha256(str(cmd).encode()+Path(src).read_bytes())
    for directory in ['include/grand','src','app','app/studio']+(['plugins/common','plugins/mac'] if src.startswith('plugins/') else []):
        for h in sorted(Path(directory).glob('*.hpp')):sig.update(h.read_bytes())
    if src=='src/board.cpp':sig.update((MODEL/'instrument_hd.inc').read_bytes())
    key=obj.with_suffix('.sha')
    if not(obj.exists() and key.exists() and key.read_text()==sig.hexdigest()):
        print(arch,src,tag,flush=True)
        invoke(cmd,obj.with_suffix('.log'))
        key.write_text(sig.hexdigest())
    return obj
def parallel(tasks):
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        return list(pool.map(lambda x:compile_unit(*x),tasks))

WIN_UI=[('plugins/common/editor.cpp',),('plugins/win/editor.cpp','win'),('app/studio/art.cpp',)]
def linkwin(out,objs,shared=False):
    cmd=['g++','-static','-s','-o',str(out)]+list(map(str,objs))+['-lgdiplus','-lgdi32','-luser32','-lole32']
    if shared:cmd+=['-shared','-Wl,--exclude-all-symbols']
    invoke(cmd,OUT/('win-link-'+Path(out).suffix[1:]+'.log'))
def windows():
    p=PUBLIC/'Windows'
    p.mkdir(exist_ok=True)
    obj=parallel([('win',s) for s in CORE+['plugins/common/engine.cpp']]+[('win',*u) for u in WIN_UI])
    for fmt in ['vst','clap']:
        rc=OUT/'win'/(fmt+'.res')
        template=Path('app/studio/studio.rc').read_text()
        rc.with_suffix('.rc').write_text(template.replace('VFT_APP','VFT_DLL').replace('grand_studio','grand_'+fmt)
            .replace('Resonant Grand.exe','Resonant Grand.'+('vst3' if fmt=='vst' else fmt)))
        invoke(['windres','-Iapp/studio','-i',str(rc.with_suffix('.rc')),'-o',str(rc),'-O','coff'],OUT/'win'/'rc.log')
        dest=p/'Resonant Grand.clap' if fmt=='clap' else p/'Resonant Grand.vst3/Contents/x86_64-win/Resonant Grand.vst3'
        dest.parent.mkdir(parents=True,exist_ok=True)
        linkwin(dest,obj+[compile_unit('win','plugins/'+fmt+'.cpp'),rc],True)
    linkwin(OUT/'plate.exe',[compile_unit('win','app/studio/art.cpp'), compile_unit('win','plugins/win/plate.cpp')])
    invoke([str(OUT/'plate.exe')],OUT/'plate.log')
    linkwin(OUT/'test.exe',[compile_unit('win','plugins/win/test.cpp')])
def configure():
    # Use one generated table for every target, including both Mac architectures.
    build=STUDIO
    invoke(['cmake','-S','.', '-B',str(build),'-G','Ninja','-DCMAKE_BUILD_TYPE=Release',
            '-DPython3_EXECUTABLE='+sys.executable,'-DGRAND_NATIVE=OFF','-DGRAND_DETAILED=ON','-DBUILD_TESTING=OFF',
            '-DCMAKE_CXX_FLAGS=-mavx2 -mfma'],OUT/'studio-config.log')
    invoke(['cmake','--build',str(build),'--target','grand_model'],OUT/'model.log')
def studio():
    build=STUDIO
    invoke(['cmake','--build',str(build),'--target','grand_studio','--parallel','4'],OUT/'studio-build.log')
    invoke([str(build/'Resonant Grand.exe'),'--selftest',str(TMP/'studio-selftest')],OUT/'studio-test.log')

FORMATS={'vst':'vst3','clap':'clap','au':'component','app':'app'}
NAME='Resonant Grand'
SIGN=next(SDK.glob('apple-codesign-*/rcodesign.exe'),None)
def thin(arch,kind):
    tasks=[(arch,s) for s in CORE+['plugins/common/engine.cpp','plugins/common/editor.cpp']]
    tasks.append((arch,'plugins/mac/view.mm',kind))
    if kind=='app':
        tasks.extend([(arch,'plugins/mac/app.mm'),(arch,'app/studio/export.cpp')])
    elif kind=='au':tasks.append((arch,'plugins/mac/unit.mm'))
    else:tasks.append((arch,'plugins/'+kind+'.cpp'))
    objs=parallel(tasks)
    out=OUT/arch/('rg-'+kind)
    cmd=driver(arch)+['-O3','-s','-o',str(out)]+list(map(str,objs))+['-Lbuild-plugins/imports',
        '-lobjc','-lFoundation','-lAppKit','-lAudioToolbox','-lCoreMIDI','-lCoreFoundation']
    if kind!='app':cmd+=['-shared']
    invoke(cmd,out.with_suffix('.log'))
    return out
def mac(kinds):
    sys.path.insert(0,str(ROOT))
    import plugins.imports
    for fmt in kinds:
        for a in ARCHS[1:]:thin(a,fmt)

if __name__=='__main__':
    targets=sys.argv[1:]
    first_format=targets.index('mac')+1 if 'mac' in targets else len(targets)
    formats=targets[first_format:]
    targets=targets[:first_format]
    if not targets or set(targets)-{'core','win','studio','mac'} or set(formats)-FORMATS.keys():
        raise SystemExit('Usage: python -B plugins/build.py [core] [win] [studio] [mac [app vst clap au]]')
    configure()
    if 'core' in targets: parallel([(a,s) for s in CORE for a in ARCHS])
    if 'win' in targets: windows()
    if 'studio' in targets: studio()
    if 'mac' in targets: mac(formats or FORMATS)
