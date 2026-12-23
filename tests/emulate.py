"""Run the real armv6 cydiatls executable on an emulated ARM1176 (needs: pip install unicorn).
Usage: python tests/emulate.py path/to/cydiatls URLPATH EXPECTED_STATUS [HEAD]"""
import os, socket, struct, sys, time
from unicorn import *
from unicorn.arm_const import *

exe, path, want = sys.argv[1], sys.argv[2], sys.argv[3]
verb = sys.argv[4] if len(sys.argv) > 4 else "GET"
b = open(exe, "rb").read()
u32 = lambda o: struct.unpack_from("<I", b, o)[0]
assert u32(0) == 0xFEEDFACE and u32(4) == 12 and u32(8) == 6, "not armv6 Mach-O"
uc = Uc(UC_ARCH_ARM, UC_MODE_ARM); uc.ctl_set_cpu_model(UC_CPU_ARM_1176)
sects, entry, sym, dsym, o = [], None, None, None, 28
for _ in range(u32(16)):
    cmd, size = u32(o), u32(o + 4)
    if cmd == 1:
        va, vs, fo, fs = struct.unpack_from("<4I", b, o + 24)
        if b[o+8:o+18] != b"__PAGEZERO":
            uc.mem_map(va, (vs + 0xFFF) & ~0xFFF); uc.mem_write(va, b[fo:fo+fs])
        for i in range(u32(o + 48)):
            s = o + 56 + 68 * i
            sects.append((b[s:s+16].rstrip(b"\0"), u32(s+32), u32(s+36), u32(s+56), u32(s+60)))
    elif cmd == 2: sym = struct.unpack_from("<4I", b, o + 8)
    elif cmd == 11: dsym = struct.unpack_from("<18I", b, o + 8)
    elif cmd == 5: entry = u32(o + 16 + 60)
    elif cmd in (0x22, 0x80000022, 0x80000028): sys.exit("FAIL load command %#x is unknown to old dyld" % cmd)
    o += size
assert entry, "no LC_UNIXTHREAD"
def name(i):
    p = sym[2] + u32(sym[0] + 12 * i); return b[p:b.index(b"\0", p)].decode()
HOOKS, HEAP, STACK = 0x70000000, 0x60000000, 0x50000000
uc.mem_map(HOOKS, 0x1000); uc.mem_write(HOOKS, struct.pack("<I", 0xE12FFF1E) * 1024)
uc.mem_map(HEAP, 0x100000); uc.mem_map(STACK, 0x100000)
imports = []
def tramp(n):
    if n not in imports: imports.append(n)
    return HOOKS + 4 * imports.index(n)
for sn, va, size, flags, first in sects:
    if flags & 0xFF in (6, 7):
        for k in range(size // 4):
            i = u32(dsym[12] + 4 * (first + k))
            if not i & 0xC0000000: uc.mem_write(va + 4 * k, struct.pack("<I", tramp(name(i))))
socks, out, heap, stats = {}, None, [HEAP + 16], {}
mine, theirs = socket.socketpair(); socks[5] = theirs
mine.sendall(f"{verb} {path} HTTP/1.1\r\nHost: 127.0.0.1:8124\r\nUser-Agent: Telesphoreo APT-HTTP/1.0\r\n\r\n".encode())
R = lambda i: uc.reg_read(UC_ARM_REG_R0 + i)
mem = lambda a, n: bytes(uc.mem_read(a, n))
def cstr(a):
    s = b""
    while (c := mem(a, 1)) != b"\0": s += c; a += 1
    return s
def alloc(d):
    a = heap[0]; uc.mem_write(a, d); heap[0] += (len(d) + 15) & ~15; return a
out = bytearray()
def call(n):
    a, c, d = R(0), R(1), R(2)
    if n == "_socket": fd = 10 + len(socks); socks[fd] = socket.socket(); return fd
    if n in ("_bind", "_listen", "_getuid", "_setuid", "_setgid", "_signal", "_shutdown", "_freeaddrinfo", "_sleep"): return 0
    if n == "_accept": return 5
    if n == "_fork": return 0
    if n == "_setsockopt":
        assert c == 0xFFFF and d in (4, 0x1005, 0x1006), "setsockopt constants"; return 0
    if n == "_getaddrinfo":
        ip = socket.gethostbyname(cstr(a).decode()); port = int(cstr(c))
        sa = alloc(struct.pack("<BBH", 16, 2, socket.htons(port)) + socket.inet_aton(ip) + bytes(8))
        uc.mem_write(R(3), struct.pack("<I", alloc(struct.pack("<8I", 0, 2, 1, 6, 16, 0, sa, 0)))); return 0
    if n == "_connect":
        ln, fam, port = struct.unpack("<BBH", mem(c, 4)); assert fam == 2
        socks[a].settimeout(30); socks[a].connect((socket.inet_ntoa(mem(c + 4, 4)), socket.ntohs(port))); return 0
    if n == "_open": assert cstr(a) == b"/dev/urandom"; return 3
    if n == "_read": x = os.urandom(d) if a == 3 else socks[a].recv(d); uc.mem_write(c, x); return len(x)
    if n == "_write":
        x = mem(c, d)
        if a == 5: out.extend(x)
        else: socks[a].sendall(x)
        return d
    if n == "_close": return 0
    if n == "_time": t = int(time.time()); a and uc.mem_write(a, struct.pack("<I", t)); return t
    if n in ("_memcpy", "_memmove"): d and uc.mem_write(a, mem(c, d)); return a
    if n == "_memset": d and uc.mem_write(a, bytes([c & 255]) * d); return a
    if n == "_memcmp": x, y = mem(a, d), mem(c, d); return (x > y) - (x < y)
    if n == "_strcmp": x, y = cstr(a), cstr(c); return (x > y) - (x < y)
    if n == "_strlen": return len(cstr(a))
    if n == "_strcpy": uc.mem_write(a, cstr(c) + b"\0"); return a
    if n in ("_strchr", "_strrchr", "_strstr"):
        s = cstr(a); i = s.find(cstr(c)) if n == "_strstr" else (s.find if n == "_strchr" else s.rfind)(bytes([c & 255]))
        return a + i if i >= 0 else 0
    if n == "_atoi":
        s = cstr(a).lstrip(); k = 0
        while k < len(s) and 48 <= s[k] <= 57: k += 1
        return int(s[:k] or 0)
    if n in ("__exit", "_exit"): uc.emu_stop(); return 0
    raise NotImplementedError(n)
err = []
def hook(u, addr, size, _):
    n = imports[(addr - HOOKS) // 4]; stats[n] = stats.get(n, 0) + 1
    try: uc.reg_write(UC_ARM_REG_R0, call(n) & 0xFFFFFFFF)
    except Exception as e: err.append((n, repr(e))); uc.emu_stop()
uc.hook_add(UC_HOOK_CODE, hook, begin=HOOKS, end=HOOKS + 0xFFF)
sp = STACK + 0xF0000; uc.mem_write(sp, struct.pack("<4I", 1, sp + 16, 0, 0) + b"cydiatls\0")
uc.reg_write(UC_ARM_REG_SP, sp); t = time.time()
try: uc.emu_start(entry, 0)
except UcError as e: err.append(("cpu", str(e), hex(uc.reg_read(UC_ARM_REG_PC))))
head, _, body = bytes(out).partition(b"\r\n\r\n")
status = head.split(b" ")[1].decode() if b" " in head else "none"
ok = status == want and not err
print("ok  " if ok else "FAIL", verb, path, status, f"body={len(body)} {time.time()-t:.1f}s", err or "", body[:110] if status == "502" else "")
if len(sys.argv) > 5: open(sys.argv[5], "wb").write(body)
sys.exit(not ok)
