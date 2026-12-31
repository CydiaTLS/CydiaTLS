"""Makes dist/*.deb without Linux. Usage: python pack.py appstore-fix|youtube-fix"""
import tarfile,io,gzip,time,re,os,sys
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),sys.argv[1])); N={'appstore-fix':'AppStoreFix','youtube-fix':'YouTubeFix'}[sys.argv[1]]
V=re.search(r'^Version: (\S+)',open('layout/DEBIAN/control').read(),re.M)[1]; T=int(time.time())-3600   # the phone's clock may be a little behind
def tar(files):
    b=io.BytesIO(); t=tarfile.open(fileobj=b,mode='w',format=tarfile.USTAR_FORMAT); seen=set()
    def add(n,d,mode):
        i=tarfile.TarInfo(n); i.mtime=T; i.mode=mode; i.uname='root'; i.gname='wheel'
        if d is None: i.type=tarfile.DIRTYPE; t.addfile(i)
        else: i.size=len(d); t.addfile(i,io.BytesIO(d))
    add('./',None,0o755)
    for n,d,m in files:
        p=n.split('/')[:-1]
        for k in range(1,len(p)+1):
            x='./'+'/'.join(p[:k])+'/'
            if x not in seen: seen.add(x); add(x,None,0o755)
        add('./'+n,d,m)
    t.close(); return gzip.compress(b.getvalue(),9,mtime=T)
rd=lambda p: open(p,'rb').read()
ctl=[(f,rd('layout/DEBIAN/'+f).replace(b'\r\n',b'\n'),0o755 if f!='control' else 0o644) for f in sorted(os.listdir('layout/DEBIAN'))]
data=[]
for r,_,fs in os.walk('layout'):
    rel=os.path.relpath(r,'layout').replace('\\','/')
    if rel.startswith('DEBIAN'): continue
    data+=[((rel+'/' if rel!='.' else '')+f,rd(os.path.join(r,f)),0o644) for f in fs]
data.append((f'Library/MobileSubstrate/DynamicLibraries/{N}.dylib',rd(f'../build/{sys.argv[1]}/{N}.dylib'),0o755))
for A in ('iphoneos-arm','darwin-arm') if N=='YouTubeFix' else ('iphoneos-arm',):   # iOS 1 uses darwin-arm; it has no App Store
    ctl2=[(n,d.replace(b'Architecture: iphoneos-arm',b'Architecture: '+A.encode()),m) for n,d,m in ctl]; dat=data
    if A=='darwin-arm':   # no MobileSubstrate there: the app is told to load the dylib, see youtube-fix/src/patch.c
        X=b'/usr/libexec/ytfix-ios1'; ctl2=[(n,re.sub(rb'(?m)^(Depends|Conflicts):.*\n',b'',d) if n=='control' else d,m) for n,d,m in ctl2 if n!='postinst']
        ctl2+=[('postinst',b'#!/bin/sh\nkillall YouTube 2>/dev/null\n'+X+b' add\nexit 0\n',0o755),('prerm',b'#!/bin/sh\nkillall YouTube 2>/dev/null\n'+X+b' remove\nexit 0\n',0o755)]
        dat=[x for x in data if 'MobileSubstrate' not in x[0]]+[('usr/lib/YouTubeFix.dylib',rd('../build/youtube-fix/YouTubeFix.dylib'),0o755),('usr/libexec/ytfix-ios1',rd('../build/youtube-fix/ytfix-ios1'),0o755)]
    out=b'!<arch>\n'
    for n,d in (('debian-binary',b'2.0\n'),('control.tar.gz',tar(ctl2)),('data.tar.gz',tar(dat))): out+=b'%-16s%-12d%-6d%-6d%-8s%-10d`\n'%(n.encode(),T,0,0,b'100644',len(d))+d+(b'\n' if len(d)&1 else b'')
    f=f'../dist/{N.lower()}_{V}_{A}.deb'; open(f,'wb').write(out); print(f,len(out),[(x[0],oct(x[2]),len(x[1])) for x in ctl2+dat])
