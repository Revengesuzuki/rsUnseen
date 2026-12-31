# Compares the page of rsunseen --all with what git says, on random repositories.
import html, random, re, subprocess, sys, os, shutil
exe, work, count = sys.argv[1], sys.argv[2], int(sys.argv[3]); random.seed(int(sys.argv[4]) if len(sys.argv) > 4 else 1)
words = ["a", "x", "<b>", "&amp;", "'", '"', "\t", " ", "\u00fc", "\u200b", "\u4e2d", "\U0001f600", "\\x00", "\\u200b", "\r", "@@ -1 +1 @@", "diff --git a/x b/x", "-", "+", "\u202e", "\0", b"\xe9", b"\xff", "```"]
def line():
    w = [random.choice(words) for _ in range(random.choice([0, 1, 3, 8, 8, 500 if random.random() < .1 else 5]))]
    return b"".join(x if isinstance(x, bytes) else x.encode() for x in w).replace(b"\n", b"")
def text(): return b"\n".join(line() for _ in range(random.randrange(12))) + random.choice([b"\n", b"", b"\r\n"])
def vary(t):
    l = t.split(b"\n")
    for _ in range(random.randrange(1, 4)):
        k = random.randrange(len(l)); r = random.random()
        if r < .4: at = random.randrange(len(l[k]) + 1); l[k] = l[k][:at] + line()[:9] + l[k][at + random.randrange(3):]
        elif r < .7: l.insert(k, line())
        elif len(l) > 1: del l[k]
    return b"\n".join(l)
def shown(s):  # what the page prints for these bytes, without colors
    return s
env = dict(os.environ, GIT_CONFIG_GLOBAL=os.devnull)
seen = lines = cut = 0
for n in range(count):
    d = os.path.join(work, "random"); shutil.rmtree(d, ignore_errors=True); subprocess.run(["git", "init", "-q", d], env=env)
    names = ["a.js", "b.svg", "c d.txt", "e/f.js", "g.pdf", "h.png"]
    A = {p: text() for p in names if random.random() < .8}; B = {p: vary(A[p]) if p in A and random.random() < .8 else text() for p in names if random.random() < .8}
    A.setdefault("k", b"1"); B[".gitattributes"] = b"* linguist-generated\n"
    s = b""
    for i, t in enumerate((A, B)):
        s += b"commit refs/heads/%s\nmark :%d\ncommitter T <t@e> %d +0000\ndata 1\nx\n" % ((b"main", b"f")[i], i + 1, i) + (b"from :1\n" if i else b"") + b"deleteall\n"
        for p, c in t.items(): s += b'M 100644 inline "%s"\ndata %d\n%s\n' % (p.encode(), len(c), c)
    subprocess.run(["git", "-C", d, "fast-import", "--quiet"], input=s, check=True, env=env)
    r = subprocess.run([exe, "--repo", d, "--format", "html", "--all", "main", "f"], capture_output=True, env=env)
    assert r.returncode in (0, 1), r
    page = r.stdout.decode("ascii")
    for part in page.split("<details")[1:]:
        name = html.unescape(re.sub("<[^>]*>", "", re.search("<summary><code>(.*?)</code>", part)[1]))
        old = re.search("<span>from</span> <code>(.*?)</code>", part); old = html.unescape(old[1]) if old else name
        a, b = A.get(old), B.get(name)
        if "This file has no text" in part: assert any(sum(c < 32 and c not in b"\t\n\r" for c in x) * 20 >= len(x) + 400 for x in (a, b) if x is not None), (n, name); continue
        got = {"-": [], "+": []}
        for m in re.finditer(r"<tr class=(\w)><td>(\d*)<td>(\d*)<td>([+-]?)<td>(.*)\n", part):
            if m[1] == "h" or m[5].startswith("<u>\\") or m[5].startswith("<u> No newline"): continue
            row = m[5]; whole = "bytes that are the same" in row; cut += whole
            for side, at in (("-", m[2]), ("+", m[3])):
                if at: got[side].append((int(at), None if whole else row))
        def want(raw):  # the same printing, written a second time
            o = b""; i = 0; text_ = raw.decode("utf-8", "surrogateescape")
            out = []
            for ch in text_:
                u = ord(ch)
                if 0xDC80 <= u <= 0xDCFF: out.append("\\x%02x" % (u - 0xDC00))
                elif (u < 32 and u != 9) or 0x7F <= u <= 0x9F or 0x202A <= u <= 0x202E: out.append("\\x%02x" % u if u < 128 else "\\u%04x" % u)
                elif u == 0x200B: out.append("\\u200b")
                else: out.append(ch)
            return "".join(out)
        for side, content in (("-", a), ("+", b)):
            rows = (content or b"").split(b"\n")
            crlf = "Every line ends with CR LF" in part
            for at, row in got[side]:
                lines += 1
                if row is None: continue
                raw = rows[at - 1]; raw = raw[:-1] if crlf and raw.endswith(b"\r") else raw
                plain = html.unescape(re.sub("</?(b|i|mark|u)>", "", row))
                assert plain == want(raw), (n, name, side, at, plain, want(raw))
        # Lines outside of the hunks have to be the same on both sides.
        rest = [[x for k, x in enumerate((c or b"").split(b"\n")) if k + 1 not in {q[0] for q in got[side]}] for side, c in (("-", a), ("+", b))]
        if a is not None and b is not None: assert [x for x in rest[0] if x] == [x for x in rest[1] if x], (n, name, rest)
        seen += 1
print(seen, "changes and", lines, "lines are what git has,", cut, "of them shortened")
