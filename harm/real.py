# The page for real changes: every line in it is compared with the files that git has, and every hidden change has to be complete.
import html, re, subprocess, sys, os, time
exe, root, count = sys.argv[1], sys.argv[2], int(sys.argv[3])
def git(d, *a, data=None): return subprocess.run(["git", "-C", d, *a], input=data, capture_output=True, check=True).stdout
def plain(raw):
    o = []
    for ch in raw.decode("utf-8", "surrogateescape"):
        u = ord(ch)
        o.append("\\x%02x" % (u - 0xDC00) if 0xDC80 <= u <= 0xDCFF else ch)
    return "".join(o)
code = re.compile(r"<mark>(.*?)</mark>")
def back(row):  # codes that the page prints for one character
    def one(m):
        c = m[1]; return "&#%d;" % int(c[2:].strip("{}"), 16)
    return html.unescape(re.sub("</?(b|i)>", "", code.sub(one, row)))
tot = dict(changes=0, pages=0, files=0, lines=0, short=0, slow=0.0, big=0, bin=0, codes={})
for d in sorted(os.listdir(root)):
    p = os.path.join(root, d)
    if not os.path.isdir(p): continue
    n0 = tot["pages"]
    for c in git(p, "rev-list", "--first-parent", "-n", str(count), "HEAD").decode().split():
        if subprocess.run(["git", "-C", p, "rev-parse", "--verify", "-q", c + "^"], capture_output=True).returncode: continue
        old, new = git(p, "rev-parse", c + "^", c).decode().split()
        t = time.time(); r = subprocess.run([exe, "--repo", p, "--direct", "--format", "html", "--all", old, new], capture_output=True); t = time.time() - t
        assert r.returncode in (0, 1), (d, c, r.stderr)
        tot["changes"] += 1; tot["slow"] = max(tot["slow"], t); tot["big"] = max(tot["big"], len(r.stdout)); tot["codes"][r.returncode] = tot["codes"].get(r.returncode, 0) + 1
        page = r.stdout.decode("ascii")
        parts = page.split("<details")[1:]
        tot["pages"] += bool(parts)
        for part in parts:
            m = re.search("<summary><code>(.*?)</code>(?: <span>from</span> <code>(.*?)</code>)?", part)
            name = back(m[1]); was = back(m[2]) if m[2] else name
            if "This file has no text" in part: tot["bin"] += 1; continue
            if "No line of the file changed" in part or "ubmodule" in part: continue
            def content(commit, path):
                r = subprocess.run(["git", "-C", p, "cat-file", "blob", commit + ":" + path], capture_output=True); return None if r.returncode else r.stdout
            sides = {"-": content(old, was), "+": content(new, name)}
            crlf = "Every line ends with CR LF" in part; tot["files"] += 1
            for side, col in (("-", 2), ("+", 3)):
                rows = (sides[side] or b"").split(b"\n"); shown = set()
                for m in re.finditer(r"<tr class=(\w)><td>(\d*)<td>(\d*)<td>([+-]?)<td>(.*)\n", part):
                    if m[1] == "h" or not m[col]: continue
                    at = int(m[col]); shown.add(at); tot["lines"] += 1
                    if "bytes that are the same" in m[5]: tot["short"] += 1; continue
                    raw = rows[at - 1]; raw = raw[:-1] if crlf and raw.endswith(b"\r") else raw
                    assert back(m[5]) == plain(raw), (d, c, name, side, at, back(m[5])[:200], plain(raw)[:200])
                if side == "-": left = [x for i, x in enumerate(rows) if i + 1 not in shown]
                elif None not in sides.values() and not re.search("characters? that|U\\+|may have", part): assert left == [x for i, x in enumerate(rows) if i + 1 not in shown], (d, c, name)
    print(d, tot["pages"] - n0, "pages", flush=True)
print(tot)
