"""Build the static Cydia repository in build/http-repo from dist/*.deb. Usage: python make-repo.py"""
import bz2, glob, gzip, hashlib, io, os, shutil, tarfile
os.chdir(os.path.dirname(os.path.abspath(__file__)))
R = "build/http-repo"; shutil.rmtree(R, ignore_errors=True); os.makedirs(R + "/debs")
def control(b):
    o = 8
    while o < len(b):
        n = int(b[o+48:o+58])
        if b[o:o+16].startswith(b"control.tar"):
            t = tarfile.open(fileobj=io.BytesIO(b[o+60:o+60+n]))
            return next(t.extractfile(m).read().decode() for m in t if os.path.basename(m.name) == "control")
        o += 60 + n + (n & 1)
h = lambda a, b: hashlib.new(a, b).hexdigest()
packages = ""
for f in sorted(glob.glob("dist/*.deb"), reverse=True):
    b = open(f, "rb").read(); shutil.copy(f, R + "/debs")
    packages += (control(b).strip() + f"\nFilename: debs/{os.path.basename(f)}\nSize: {len(b)}\nMD5sum: {h('md5', b)}\n"
                 f"SHA1: {h('sha1', b)}\nSHA256: {h('sha256', b)}\n\n")
p = packages.encode()
files = {"Packages": p, "Packages.bz2": bz2.compress(p), "Packages.gz": gzip.compress(p, mtime=0)}
rel = ("Origin: CydiaTLS\nLabel: CydiaTLS\nSuite: stable\nVersion: 1.0\nCodename: ios\nArchitectures: iphoneos-arm darwin-arm\n"
       "Components: main\nDescription: CydiaTLS, App Store Fix and YouTube Fix for iOS 1-4\n")
for title, a in (("MD5Sum", "md5"), ("SHA1", "sha1"), ("SHA256", "sha256")):
    rel += title + ":\n" + "".join(f" {h(a, d)} {len(d)} {n}\n" for n, d in files.items())
files["Release"] = rel.encode()
files["index.html"] = (b'<html><head><title>CydiaTLS</title><meta name="viewport" content="width=320"></head>'
  b'<body style="font-family:Helvetica;margin:16px"><img src="CydiaIcon.png" width="60" height="60"><h2>CydiaTLS</h2><p>HTTPS repositories in Cydia on iOS 1-4 (armv6).</p>'
  b'<p>Also here, for iOS 3: <b>App Store Fix</b> (browsing and search) and <b>YouTube Fix</b> (beta).</p>'
  b'<p>Add this source in Cydia:<br><b>http://cydiatls.surge.sh/</b></p><p><a href="https://github.com/CydiaTLS/CydiaTLS">Source code</a></p><p>Author: iPhone4S67<br>TikTok: <a href="https://www.tiktok.com/@iphone4s.67">@iphone4s.67</a></p></body></html>')
files["CydiaIcon.png"] = open("assets/CydiaIcon.png", "rb").read()   # shown by Cydia next to the source
for n, d in files.items(): open(f"{R}/{n}", "wb").write(d)
