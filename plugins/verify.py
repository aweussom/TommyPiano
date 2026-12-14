"""Cross-host integrity audit, independent of macOS Gatekeeper and auval."""
from plugins.package import *

def symbols(blob,cmds):
    sym=cmds[2]
    off,n,strings,_=struct.unpack_from('<4I',sym,8)
    for i in range(n):
        pos,typ,section,desc,value=struct.unpack_from('<IBBHQ',blob,off+i*16)
        if typ&1 and value:
            yield blob[strings+pos:blob.index(0,strings+pos)].decode()

def sha(data):return hashlib.sha256(data).digest()
def check_code(contents,identifier,sl,cmds):
    start,size=struct.unpack_from('<II',cmds[29],8)
    superblob=sl[start:start+size]
    magic,length,count=struct.unpack_from('>3I',superblob)
    assert magic==0xfade0cc0 and length<=size and count>=1
    slots={}
    for i in range(count):
        kind,offset=struct.unpack_from('>II',superblob,12+i*8)
        n=struct.unpack_from('>I',superblob,offset+4)[0]
        slots[kind]=superblob[offset:offset+n]
    cd=slots[0]
    magic,length,ver,flags,h,ident,special,total,limit,width,algorithm,_,page=struct.unpack_from('>9I4B',cd)
    assert magic==0xfade0c02 and flags&2 and width==32 and algorithm==2
    assert cd[ident:cd.index(0,ident)].decode()==identifier
    assert limit==start and total==(start+(1<<page)-1)>>page
    assert special>=3
    assert cd[h-32:h]==sha((contents/'Info.plist').read_bytes())
    assert cd[h-64:h-32]==sha(slots[2])
    assert cd[h-96:h-64]==sha((contents/'_CodeSignature/CodeResources').read_bytes())
    for i in range(total):
        assert cd[h+i*32:h+(i+1)*32]==sha(sl[i<<page:min((i+1)<<page,limit)])
    return total

def verify(kind):
    path=PUBLIC/'macOS'/(NAME+'.'+FORMATS[kind])/'Contents'
    plist=plistlib.loads((path/'Info.plist').read_bytes())
    resources=plistlib.loads((path/'_CodeSignature/CodeResources').read_bytes())
    for item in (path/'Resources').glob('*'):
        assert resources['files2'][item.relative_to(path).as_posix()]['hash2']==sha(item.read_bytes())
    if kind=='au':
        plugin=plist['AudioComponents'][0]
        assert (plugin['type'],plugin['subtype'],plugin['manufacturer'])==('aumu','RGrd','Nfox')
    b=(path/'MacOS'/plist['CFBundleExecutable']).read_bytes()
    assert struct.unpack_from('>2I',b)==(0xcafebabe,2)
    for i,cpu in enumerate([0x01000007,0x0100000c]):
        c,subtype,off,size,alignment=struct.unpack_from('>5I',b,8+i*20)
        assert c==cpu and off%(1<<alignment)==0 and off+size<=len(b)
        sl=b[off:off+size]
        assert struct.unpack_from('<4I',sl)==(0xfeedfacf,c,subtype,2 if kind=='app' else 8)
        cmds=dict(commands(sl))
        assert struct.unpack_from('<II',cmds[0x32],8)==(1,13<<16)
        exports=set(symbols(sl,cmds))
        required={'vst':{'_bundleEntry','_bundleExit','_GetPluginFactory'},'clap':{'_clap_entry'},
                  'au':{'_ResonantGrandFactory'},'app':set()}[kind]
        assert required.issubset(exports)
        if kind=='app':assert 0x80000028 in cmds
        else:assert 13 not in cmds
        if kind=='au':assert b'NefoxyaGrand12Factory' in sl
        for op,cmd in commands(sl):
            if op==12:assert cmd[24:].startswith((b'/usr/lib/',b'/System/Library/Frameworks/'))
        pages=check_code(path,plist['CFBundleIdentifier'],sl,cmds)
        print(f'PASS {FORMATS[kind]:10} {["x86_64","arm64"][i]:7} macOS 13+, entry point(s), system libraries, ad hoc SHA-256 ({pages} pages + resources)')
if __name__=='__main__':
    print('Static checks only. Run codesign, auval and a DAW on macOS to validate loading and playback.')
    for k in FORMATS:verify(k)
