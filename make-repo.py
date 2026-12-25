"""Build the static Cydia repository in build/http-repo from dist/*.deb. Usage: python make-repo.py"""
import bz2, glob, gzip, hashlib, html, io, os, shutil, subprocess, tarfile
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
       "Components: main\nDescription: HTTPS repositories for Cydia on iOS 1-4\n")
for title, a in (("MD5Sum", "md5"), ("SHA1", "sha1"), ("SHA256", "sha256")):
    rel += title + ":\n" + "".join(f" {h(a, d)} {len(d)} {n}\n" for n, d in files.items())
files["Release"] = rel.encode()
files["index.html"] = (b'<html><head><title>CydiaTLS</title><meta name="viewport" content="width=320"></head>'
  b'<body style="font-family:Helvetica;margin:16px"><img src="CydiaIcon.png" width="60" height="60"><h2>CydiaTLS</h2><p>HTTPS repositories in Cydia on iOS 1-4 (armv6).</p>'
  b'<p>Add this source in Cydia:<br><b>http://cydiatls.surge.sh/</b></p><p><a href="source.html">Source code</a></p></body></html>')
files["CydiaIcon.png"] = open("assets/CydiaIcon.png", "rb").read()   # shown by Cydia next to the source
for n, d in files.items(): open(f"{R}/{n}", "wb").write(d)
# Source page and archive, made from the last commit
git = lambda *a: subprocess.run(("git",) + a, check=True, capture_output=True).stdout
open(R + "/cydiatls-source.zip", "wb").write(git("archive", "--format=zip", "--prefix=CydiaTLS/", "HEAD"))
names = [n for n in git("ls-files").decode().split("\n") if n and not n.endswith((".deb", ".png"))]
names.sort(key=lambda n: (n != "README.md", n))
page = ['<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>CydiaTLS source code</title><meta name="viewport" content="width=device-width">'
        '<style>body{font:16px/1.5 Helvetica,Arial,sans-serif;max-width:900px;margin:0 auto;padding:16px;color:#17323c}a{color:#0c5c7a}'
        'pre{background:#f1f6f7;padding:12px;overflow:auto;font-size:13px;line-height:1.4}</style></head><body>'
        '<img src="CydiaIcon.png" width="60" height="60" alt=""><h1>CydiaTLS source code</h1><p><a href="cydiatls-source.zip">Download everything (zip)</a></p><ul>']
page += [f'<li><a href="#{html.escape(n)}">{html.escape(n)}</a></li>' for n in names] + ["</ul>"]
page += [f'<h2 id="{html.escape(n)}">{html.escape(n)}</h2><pre>{html.escape(open(n, encoding="utf8").read())}</pre>' for n in names]
open(R + "/source.html", "w", encoding="utf8", newline="\n").write("".join(page) + "</body></html>")
