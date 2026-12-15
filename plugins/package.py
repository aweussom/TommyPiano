from plugins.build import *

def commands(blob):
    off=32
    for _ in range(struct.unpack_from('<I',blob,16)[0]):
        op,size=struct.unpack_from('<II',blob,off)
        yield op,blob[off:off+size]
        off+=size

def bundle_slice(cpu,kind):
    b=bytearray((OUT/cpu/('rg-'+kind)).read_bytes())
    # Zig emits MH_DYLIB. Use the plugin file type MH_BUNDLE, which does not
    # carry an install name. Do this before signing, keeping all segments fixed.
    if kind!='app':
        assert struct.unpack_from('<I',b,12)[0]==6
    if kind in FORMATS:
        items=list(commands(b))
        keep=[x for op,x in items if op not in (13,42)]  # remove install name and empty LC_SOURCE_VERSION to make room for the signature
        assert any(op==42 for op,_ in items)
        size=struct.unpack_from('<I',b,20)[0]
        data=b''.join(keep)
        b[32:32+size]=data.ljust(size,b'\0')
        struct.pack_into('<III',b,12,2 if kind=='app' else 8,len(keep),len(data))
    return b

def universal(kind):
    fat=bytearray(48)
    struct.pack_into('>II',fat,0,0xcafebabe,2)
    for i,cpu in enumerate(['x86_64','aarch64']):
        b=bundle_slice(cpu,kind)
        fat+=b'\0'*(-len(fat)%16384)
        struct.pack_into('>5I',fat,8+i*20,*struct.unpack_from('<II',b,4),len(fat),len(b),14)
        fat+=b
    return fat

def make_bundle(kind):
    suffix=FORMATS[kind]
    bundle=PUBLIC/'macOS'/(NAME+'.'+suffix)
    contents=bundle/'Contents'
    res=contents/'Resources'
    res.mkdir(parents=True,exist_ok=True)
    (contents/'MacOS').mkdir(exist_ok=True)
    info=dict(CFBundleName=NAME,CFBundleDisplayName=NAME,CFBundleExecutable=NAME,CFBundleInfoDictionaryVersion='6.0',
        CFBundlePackageType='APPL' if kind=='app' else 'BNDL',CFBundleIdentifier='com.nefoxya.resonantgrand.'+kind,
        CFBundleVersion='12.1.0',CFBundleShortVersionString='12.1.0',LSMinimumSystemVersion='13.0',
        NSHumanReadableCopyright='© Nefoxya 2026 v12.1 Public release',CFBundleDevelopmentRegion='en',
        CFBundleLocalizations=['en','ru'],NSHighResolutionCapable=True)
    if kind=='au':
        info['AudioComponents']=[dict(name='Nefoxya: Resonant Grand',description='Resonant Grand',
            manufacturer='Nfox',type='aumu',subtype='RGrd',version=(12<<16)|(1<<8),factoryFunction='ResonantGrandFactory',
            sandboxSafe=True,tags=['Piano','Synthesizer'])]
    if kind=='app':
        info['NSPrincipalClass']='NSApplication'
        info['LSApplicationCategoryType']='public.app-category.music'
        info['CFBundleIconFile']='Grand.icns'
        png=Path('app/studio/grand.ico').read_bytes()[22:]
        assert png[:4]==b'\x89PNG'
        (res/'Grand.icns').write_bytes(struct.pack('>4sI4sI',b'icns',len(png)+16,b'ic08',len(png)+8)+png)
    (contents/'Info.plist').write_bytes(plistlib.dumps(info))
    (contents/'PkgInfo').write_text(info['CFBundlePackageType']+'Nfox')
    shutil.copyfile(OUT/'plate.png',res/'plate.png')
    target=contents/'MacOS'/NAME
    target.write_bytes(universal(kind))
    invoke([str(SIGN),'sign',str(bundle)],OUT/(kind+'-sign.log'))
    print('ad hoc',bundle,target.stat().st_size,flush=True)

if __name__=='__main__':
    for kind in (sys.argv[1:] or FORMATS):make_bundle(kind)
