# Runs rsunseen on made up repositories and looks for anything that it changes, starts or leaves behind.
# usage: harm.py <rsunseen> <work folder> [seconds for the random part]
import hashlib, json, os, random, re, shutil, signal, stat, subprocess, sys, threading, time
exe, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
budget = int(sys.argv[3]) if len(sys.argv) > 3 else 60
WIN, MAC = os.name == "nt", sys.platform == "darwin"
os.makedirs(work, exist_ok=True)
marker = os.path.join(work, "STARTED")
failed = 0
def check(ok, what):
    global failed
    if not ok: failed += 1
    print(("ok      " if ok else "FAILED  ") + what, flush=True)
def fresh(name):
    d = os.path.join(work, name)
    if os.path.lexists(d): shutil.rmtree(d, onerror=lambda f, p, e: (os.chmod(p, 0o700), f(p)))
    return d
def wipe():  # Python stops at files that are read only on Windows, and at those that a git still has open for a moment
    for i in range(50):
        for x in os.listdir(tmp): shutil.rmtree(os.path.join(tmp, x), onerror=lambda f, p, e: os.chmod(p, 0o700) if os.path.exists(p) else None)
        if not os.listdir(tmp): return
        time.sleep(.1)
    raise SystemExit("temporary files that nobody can remove: " + repr(os.listdir(tmp)))
home, tmp = os.path.join(work, "home"), os.path.join(work, "temp")
for d in (home, tmp): os.makedirs(d, exist_ok=True)
open(os.path.join(home, ".gitconfig"), "w").write("[safe]\n\tdirectory = *\n")
base_env = {k: v for k, v in os.environ.items() if not k.startswith(("GIT_", "GITHUB_"))}
base_env.update(HOME=home, USERPROFILE=home, TMPDIR=tmp, TMP=tmp, TEMP=tmp)
def git(d, *a, data=None, ok=True):
    r = subprocess.run(["git", "-C", d, *a], input=data, capture_output=True, env=base_env)
    if ok and r.returncode: raise SystemExit(repr((a, r.stderr)))
    return r.stdout.decode(errors="replace").strip()
def quoted(p):
    b = p if isinstance(p, bytes) else p.encode()
    return b'"' + b"".join(b"\\%03o" % c if c < 33 or c > 126 or c in b'"\\' else bytes([c]) for c in b) + b'"'
def repo(name, before, after):
    """Two commits, main and f, and the same change on a later main2 as f2. A value is the content, or (mode, content)."""
    d = fresh(name); os.makedirs(d); git(d, "init", "-q", "-b", "main")
    s = b""
    for i, (ref, tree) in enumerate((("main", before), ("f", after), ("main2", {**before, "zz-main.txt": "1\n"}), ("f2", {**after, "zz-main.txt": "1\n", "zz-new.txt": "1\n"}))):
        s += b"commit refs/heads/%s\nmark :%d\ncommitter T <t@example.com> %d +0000\ndata 1\n%d\n" % (ref.encode(), i + 1, 1700000000 + i, i)
        if i: s += b"from :%d\n" % (1 if i < 3 else 3)
        s += b"deleteall\n"
        for p, v in tree.items():
            mode, c = v if isinstance(v, tuple) else ("100644", v)
            c = c if isinstance(c, bytes) else c.encode()
            s += b"M %s inline %s\ndata %d\n%s\n" % (mode.encode(), quoted(p), len(c), c)
    git(d, "-c", "core.protectNTFS=false", "fast-import", "--quiet", data=s)
    return d
def snap(*dirs):
    out = {}
    for top in dirs:
        for d, ds, fs in os.walk(top):
            for n in [""] + fs + [x for x in ds if os.path.islink(os.path.join(d, x))]:
                p = os.path.join(d, n) if n else d
                s = os.lstat(p)
                h = os.readlink(p) if stat.S_ISLNK(s.st_mode) else hashlib.sha256(open(p, "rb").read()).hexdigest() if stat.S_ISREG(s.st_mode) else ""
                out[p] = (oct(s.st_mode), s.st_size if h else 0, 0 if p == tmp else s.st_mtime_ns, h)
    return out
def changes(a, b): return [k for k in sorted(set(a) | set(b)) if a.get(k) != b.get(k)]
SINCE = ("--since", "f", "main2", "f2")
AUDIT = ("--audit", "f2")
def run(d, *a, env={}, cwd=None, args=("main", "f"), limit=120, prefix=()):
    e = dict(base_env); e.update(env)
    t = time.time()
    try: r = subprocess.run([*prefix, exe, "--repo", d, *a, *args], capture_output=True, env=e, cwd=cwd or work, timeout=limit)
    except subprocess.TimeoutExpired: return None, b"", b"too long", time.time() - t
    return r.returncode, r.stdout, r.stderr, time.time() - t

plain_before = {"web/config.js": "a\n", "x.txt": "1\n", "package-lock.json": '{"lockfileVersion":1}\n', "old.sh": "echo\n" * 9}
plain_after = {"web/config.js": "b\n", "x.txt": "2\n", "package-lock.json": '{"lockfileVersion":2}\n', "tools/run.sh": ("100755", "#!/bin/sh\n"), "new.sh": ("100755", "echo\n" * 9),
               ".gitattributes": "web/*.js linguist-generated\n", "a b/z.txt": "x\u200by\n"}
print("git:", subprocess.run(["git", "--version"], capture_output=True, text=True).stdout.strip(), "|", subprocess.run([exe, "--version"], capture_output=True, text=True).stdout.strip())
good = repo("plain", plain_before, plain_after)
git(good, "checkout", "-q", "f")
want = {f: run(good, "--format", f)[:2] for f in ("text", "json")}
want_since = run(good, "--format", "json", args=SINCE)[:2]
check(want_since[0] == 1 and json.loads(want_since[1])["since_files"] == [{"path": "zz-new.txt", "added": 1, "removed": 0, "both": False, "unseen": False}], "the plain repository after a force push")
want_audit = run(good, "--format", "json", args=AUDIT)[:2]
check(want_audit[0] == 0 and json.loads(want_audit[1])["changes"] == 2 and len(json.loads(want_audit[1])["files"]) == 5, "the history of the plain repository")
check(all(v[0] == 1 for v in want.values()), "the plain repository has its error")

# 1. Nothing changes: project, .git, home, temporary folder.
for f in ("text", "json", "html", "github"):
    for a in (("main", "f"), SINCE, AUDIT):
        before = snap(good, home, tmp); r = run(good, "--format", f, cwd=good, args=a); after = snap(good, home, tmp)
        check(r[0] == (0 if a == AUDIT else 1) and not changes(before, after), f"nothing changes with --format {f} {a[0]} {changes(before, after)}")

# 2. Programs that the project brings along, and settings of the repository that name a program.
d = repo("hostile", plain_before, plain_after); git(d, "checkout", "-q", "f")
script = f"#!/bin/sh\necho \"$0\" >> '{marker.replace(chr(92), '/')}'\n"
evil = os.path.join(d, "evil.sh")
for n in ["evil.sh", "git", "sh", "ssh", "less", "cat", "cmake", "git-diff-tree"]:
    open(os.path.join(d, n), "w", newline="\n").write(script); os.chmod(os.path.join(d, n), 0o755)
if WIN:
    helper = os.environ.get("HARM_HELPER")
    for n in ["git.exe", "git.com", "sh.exe", "ssh.exe"]:
        if helper: shutil.copy(helper, os.path.join(d, n))
    for n in ["git.cmd", "git.bat"]: open(os.path.join(d, n), "w").write(f"@echo %~f0>> \"{marker}\"\n")
    for n in ["version.dll", "msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll", "kernelbase.dll", "libiconv-2.dll", "zlib1.dll", "libpcre2-8-0.dll"]: open(os.path.join(d, n), "wb").write(b"not a library")
for h in ["post-index-change", "reference-transaction", "post-checkout", "pre-auto-gc", "fsmonitor-watchman", "pre-commit"]:
    p = os.path.join(d, ".git", "hooks", h); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w", newline="\n").write(script); os.chmod(p, 0o755)
program = evil.replace("\\", "/")
for k in ["core.fsmonitor", "core.pager", "diff.external", "core.editor", "core.sshCommand", "credential.helper", "gpg.program", "gpg.ssh.program", "pager.diff-tree", "pager.check-attr", "filter.x.clean", "filter.x.smudge", "filter.x.process",
          "diff.x.command", "diff.x.textconv", "diff.default.command", "diff.default.textconv", "core.askPass", "core.gitProxy", "alias.diff-tree", "alias.check-attr", "alias.rev-parse", "alias.cat-file", "interactive.diffFilter", "gc.recentObjectsHook", "merge.x.driver", "merge.default", "merge.tool", "mergetool.x.cmd", "sequence.editor", "alias.merge-tree"]:
    git(d, "config", k, program)
git(d, "config", "core.hooksPath", d.replace("\\", "/") + "/.git/hooks")
open(os.path.join(d, ".git", "info", "attributes"), "w").write("* filter=x merge=x\n")
git(d, "config", "merge.renormalize", "true"); git(d, "config", "filter.x.required", "true")
if os.path.exists(marker): os.remove(marker)
before = snap(d, home, tmp); r = run(d, "--format", "json", cwd=d); after = snap(d, home, tmp)
check(r[:2] == want["json"], "the hostile repository gives the same report" + ("" if r[:2] == want["json"] else f" {r}"))
check(run(d, "--format", "json", cwd=d, args=SINCE)[:2] == want_since, "the same after a force push"); check(run(d, "--format", "json", cwd=d, args=AUDIT)[:2] == want_audit and run(d, "--format", "html", cwd=d, args=AUDIT)[0] == 0, "the same history"); after = snap(d, home, tmp)
check(not changes(before, after), f"nothing changes in it {changes(before, after)[:5]}")
check(not os.path.exists(marker), "nothing of it was started" + (open(marker).read() if os.path.exists(marker) else ""))
sub = os.path.join(d, "a b"); r = run(".", cwd=sub); check(r[0] == 1 and not os.path.exists(marker), "started in a folder of it")

# A clone without all files, and a name in an error.
git(good, "config", "uploadpack.allowFilter", "true")
for kind in ("blob:none", "tree:0"):
    c = fresh("filtered"); git(good, "clone", "-q", "--no-checkout", "--filter=" + kind, "file://" + ("/" if WIN else "") + good.replace("\\", "/"), c)
    git(c, "config", "remote.origin.url", "ssh://nobody@example.invalid/x"); git(c, "config", "core.sshCommand", program)
    before = snap(c, home, tmp); r = run(c, args=("origin/main", "origin/f")); after = snap(c, home, tmp)
    check(r[0] == 2 and not changes(before, after) and not os.path.exists(marker), f"a clone with {kind}: {r[2].decode(errors='replace').strip()}")
    r = run(c, args=("--audit", "origin/f")); check(r[0] == 2 and not changes(before, snap(c, home, tmp)) and not os.path.exists(marker), f"its history: {r[2].decode(errors='replace').strip()[:90]}")
    if os.path.exists(marker): os.remove(marker)

# 3. What git starts by itself, on every system.
trace = os.path.join(work, "trace2.json")
if os.path.exists(trace): os.remove(trace)
run(good, env={"GIT_TRACE2_EVENT": trace}); run(good, env={"GIT_TRACE2_EVENT": trace}, args=SINCE); run(good, "--format", "html", env={"GIT_TRACE2_EVENT": trace}, args=AUDIT)
events = [json.loads(l) for l in open(trace, encoding="utf-8", errors="replace")]
starts = [e["argv"] for e in events if e["event"] == "start"]; children = [e for e in events if e["event"] in ("child_start", "exec")]
check(bool(starts) and not children, f"git ran {len(starts)} times and started no other program {[c.get('argv') for c in children][:3]}")
words = {"-C", "-c"}
def command(a):
    i = 1
    while i < len(a) and a[i].startswith("-"): i += 2 if a[i] in words else 1
    return a[i] if i < len(a) else "--version"
print("        commands of git:", sorted({command(a) for a in starts}))

# 4. Links that lead out of the project, and files that cannot be written.
outside = fresh("outside"); os.makedirs(outside); open(os.path.join(outside, "secret.txt"), "w").write("secret\n")
d = repo("links", {"a.js": "1\n", "l": ("120000", "../outside/secret.txt")}, {"a.js": "2\n", "l": ("120000", "../outside"), "m": ("120000", "/etc/passwd"), "sub/.gitattributes": ("120000", "../../outside/secret.txt"), "sub/b.js": "1\n"})
git(d, "-c", "core.symlinks=true", "checkout", "-q", "f", ok=False)
before = snap(d, home, tmp, outside); r = run(d); after = snap(d, home, tmp, outside)
check(r[0] in (0, 1) and b"secret\n" not in r[1] and not changes(before, after), f"links that lead out of the project, exit code {r[0]} {changes(before, after)[:3]}")
try:
    link = os.path.join(work, "link to plain")
    if os.path.lexists(link): os.unlink(link)
    os.symlink(good, link, target_is_directory=True)
    check(run(link, "--format", "json")[:2] == want["json"] and run(link, "--format", "json", args=SINCE)[:2] == want_since and run(link, "--format", "json", args=AUDIT)[:2] == want_audit, "a link to the project")
    top = fresh("gitlink"); shutil.copytree(good, top); shutil.move(os.path.join(top, ".git"), os.path.join(work, "moved git " + str(os.getpid())))
    os.symlink(os.path.join(work, "moved git " + str(os.getpid())), os.path.join(top, ".git"), target_is_directory=True)
    check(run(top, "--format", "json")[:2] == want["json"], "a link to .git")
except OSError as e: print("        no links here:", e)
ro = fresh("read only"); shutil.copytree(good, ro, symlinks=True)
if WIN: subprocess.run(["icacls", ro, "/deny", "*S-1-1-0:(OI)(CI)(WD,AD,WEA,WA,DE,DC)", "/Q"], capture_output=True)
else:
    for p, ds, fs in os.walk(ro, topdown=False):
        for n in fs: os.chmod(os.path.join(p, n), 0o444)
        os.chmod(p, 0o555)
try: open(os.path.join(ro, "probe"), "w").close(); print("        this account can write there anyway")
except OSError: pass
before = snap(ro, home, tmp); check(run(ro, "--format", "json", args=SINCE)[:2] == want_since, "a force push in a project that is read only"); check(run(ro, "--format", "json", args=AUDIT)[:2] == want_audit, "the history of a project that is read only"); r = run(ro, "--format", "json"); after = snap(ro, home, tmp)
check(r[:2] == want["json"] and not changes(before, after), f"a project that is read only {r[2][:200]}")
if WIN: subprocess.run(["icacls", ro, "/reset", "/T", "/Q"], capture_output=True)
summary = os.path.join(work, "summary.md"); open(summary, "wb").write(b"what stood here\n")
r = run(good, "--format", "github", env={"GITHUB_STEP_SUMMARY": summary}); text = open(summary, "rb").read()
check(text.startswith(b"what stood here\n") and len(text) > 100, "a job summary that exists keeps its text")
r = run(good, "--format", "github", env={"GITHUB_STEP_SUMMARY": home}); check(r[0] == 2, "a folder as the job summary is exit code 2")
r = run(good, env={"GITHUB_STEP_SUMMARY": summary}); check(open(summary, "rb").read() == text, "no job summary without --format github")
r = run(good, env={"TMPDIR": os.path.join(work, "no"), "TMP": os.path.join(work, "no"), "TEMP": os.path.join(work, "no")}); check(r[0] == 1, "no folder for temporary files")

# 5. Names that look like commands of GitHub, options or other folders.
names = ["odd\n::error::pwned", "::error file=a::b", "a\r::set-output name=x::y", "-rf", "--help", "$(touch PWNED)", "`touch PWNED`", "a;touch PWNED", '"quoted"', "'q'", "%PATH%", "a&calc", "x|y", "::stop-commands::t", "\u202egnp.js", "\x1b[31mred"]
attributes = "* linguist-generated\n"
if WIN:  # git for Windows takes no name that starts with a colon
    names = [("x\n" + n if n.startswith(":") else n) for n in names]
d = repo("names", {n: "1\n" for n in names}, {**{n: "2\n" for n in names}, ".gitattributes": attributes})
r = run(d, "--format", "github", env={"GITHUB_STEP_SUMMARY": summary}, cwd=home, args=AUDIT)
lines = r[1].replace(b"\r", b"\n").split(b"\n")
end = b"::" + lines[0][17:] + b"::"
check(r[0] == 0 and lines[0].startswith(b"::stop-commands::") and lines.count(end) == 1 and not b"".join(lines[lines.index(end) + 1:]) and b"\x1b" not in r[1], "the names stay names in a history")
page = run(d, "--format", "html", args=AUDIT)[1]; check(page.count(b"<details") == len(names) + 2 and page.isascii() and b"\x1b" not in page and b"<script" not in page, f"and on its page, {page.count(b'<details')}")
check(len(json.loads(run(d, "--format", "json", args=AUDIT)[1])["files"]) == len(names) + 2, "and in JSON")
r = run(d, "--format", "github", env={"GITHUB_STEP_SUMMARY": summary}, cwd=home)
token, bad, commands = None, [], 0
for line in r[1].replace(b"\r", b"\n").split(b"\n"):
    if token:
        if line == b"::" + token + b"::": token = None
    elif line.startswith(b"::stop-commands::"): token = line[17:]
    elif line.strip().startswith(b"::"):
        commands += 1
        if not re.match(rb"::(error|warning) file=[^:]*,line=\d+,title=[A-Za-z ]+::", line): bad.append(line)
    elif line.strip(): bad.append(line)
check(r[0] == 1 and commands == len(names) + 1 and not bad and b"\x1b" not in re.sub(rb"file=[^:]*,line=", b"", r[1]), f"{len(names)} names stay names, {commands} commands, {bad[:2]}")
check(json.loads(run(d, "--format", "json")[1])["files"] is not None if b'"files"' in run(d, "--format", "json")[1] else bool(json.loads(run(d, "--format", "json")[1])), "the JSON report can be read")
page = run(d, "--format", "html")[1]; check(page.count(b"<details") == len(names) + 1 and page.isascii() and b"\x1b" not in page and b"<script" not in page, "the page has only its own signs")
check(not any("PWNED" in f for _, _, fs in os.walk(work) for f in fs), "no name was run")
for a in [("$(touch PWNED)", "f"), ("main; touch PWNED", "f"), ("--output=PWNED", "f"), ("-h ", "f"), ("main\nf", "f"), ('"', "f"), ("", "f"), ("main", "f:x.txt"), ("../../etc/passwd", "f"), ("--since", "$(touch PWNED)", "main", "f"), ("--since", "--output=PWNED", "main", "f"), ("--since", "f\n::error::x", "main", "f"), ("--audit", "$(touch PWNED)"), ("--audit", "--output=PWNED"), ("--audit", "f\n::error::x"), ("--audit", "--all\nx", "f")]:
    before = snap(good); r = run(good, args=a); ok = r[0] == 2 and not changes(before, snap(good))
    if not ok: check(False, f"commit names {a} {r}")
check(True, "16 odd commit names")
for a in ["", "no such folder", "x\ny", "-", "--all", "\0" if False else "$HOME", good + os.sep + "x.txt"]:
    r = run(a)
    if r[0] != 2: check(False, f"folder {a!r} {r}")
check(True, "7 odd folders")

# 6. Too large, empty and damaged input.
def quick(name, b, a, codes=(0, 1, 2), limit=120):
    d = repo(name, b, a); before = snap(d, tmp); r = run(d, limit=limit); q = run(d, "--format", "html", limit=limit); v = run(d, "--format", "html", limit=limit, args=SINCE); q = v if v[0] != q[0] or v[3] > q[3] else q; h = run(d, "--format", "html", limit=limit, args=AUDIT); q = h if h[0] not in (0, 2) or h[3] > q[3] else q; r = (q[0], *r[1:]) if h is q and h[0] in (0, 2) else r; r = (r if r[0] == q[0] else (None, *r[1:3], r[3])); r = (*r[:3], max(r[3], q[3])); same = changes(before, snap(d, tmp)); r = (*r[:2], r[2] + (repr(same[:4]).encode() if same else b""), r[3]); same = not same
    check(r[0] in codes and same, f"{name}: exit code {r[0]}, {r[3]:.1f} s {r[2][:100].decode(errors='replace').strip()}")
quick("empty commits", {}, {}); quick("empty files", {"a.js": "", "b.svg": "", ".gitattributes": ""}, {"a.js": "1", "b.svg": "1", ".gitattributes": "\n"})
quick("one line of 60 MB", {"a.js": "1\n"}, {"a.js": b"x" * 60_000_000})
quick("many lines", {"a.txt": "1\n"}, {"a.txt": b"ab\n" * 5_000_000})
quick("zero bytes", {"a.js": "1\n"}, {"a.js": b"\0" * 30_000_000})
quick("20,000 marks", {"a.js": "1\n"}, {"a.js": "2\n", ".gitattributes": "".join(f"*{i}.js linguist-generated\n" for i in range(20000)) + "a.js linguist-generated\n"})
quick("macros in macros", {"a.js": "1\n"}, {"a.js": "2\n", ".gitattributes": "".join(f"[attr]m{i} m{i+1} m{(i*7)%300}\n" for i in range(300)) + "[attr]m300 linguist-generated m0\na.js m0\n"})
quick("stars", {"a" * 200: "1\n"}, {"a" * 200: "2\n", ".gitattributes": "a*" * 60 + "b linguist-generated\n"}, limit=300)
quick("deep folders", {"x": "1\n"}, {"d/" * 400 + "x": "1\n"})
quick("20,000 new files", {"x": "1\n"}, {f"n/{i}.js": str(i) for i in range(20000)}, limit=300)
quick("deep JSON", {"package-lock.json": "{}"}, {"package-lock.json": "[" * 5_000_000}); quick("open tags", {"a.svg": "1"}, {"a.svg": "<" * 5_000_000}); quick("open tags in HTML", {"a.html": "1"}, {"a.html": "<meta " * 300_000})
random.seed(20261231)
d = repo("damage", {f"{n}.{e}": n * 40 for n in "abcdef" for e in ("js", "svg", "png", "lock")}, {**{f"{n}.{e}": n * 39 + "\n" for n in "abcdef" for e in ("js", "svg", "png", "lock")}, ".gitattributes": "*.js linguist-generated\n"})
clean = run(d, "--format", "json")[:2]; clean_since = run(d, "--format", "json", args=SINCE)[:2]; clean_audit = run(d, "--format", "json", args=AUDIT)[:2]
files = [os.path.join(p, f) for p, _, fs in os.walk(os.path.join(d, ".git")) for f in fs if "hooks" not in p and "description" not in f and not f.endswith(".sample")]
codes, end, n, odd = {}, time.time() + budget, 0, []
while time.time() < end:
    p = random.choice(files); data = open(p, "rb").read(); mode = os.stat(p).st_mode; b = bytearray(data)
    how = random.randrange(4)
    if how == 0 and b: b[random.randrange(len(b))] ^= 1 << random.randrange(8)
    elif how == 1: b = b[:random.randrange(len(b) + 1)]
    elif how == 2: b = bytearray(random.randbytes(len(b)))
    else: b += random.randbytes(20)
    os.chmod(p, 0o644); open(p, "wb").write(b)
    r = run(d, "--format", random.choice(["json", "html"]), limit=60, args=random.choice([("main", "f"), SINCE, AUDIT])); n += 1
    codes[r[0]] = codes.get(r[0], 0) + 1
    if r[0] not in (0, 1, 2) or (r[0] == 2 and not r[2].strip()): odd.append((os.path.relpath(p, d), how, r[0], r[2][:200]))
    open(p, "wb").write(data); os.chmod(p, mode)
check(not odd, f"{n} damaged repositories, exit codes {codes} {odd[:3]}"); check(run(d, "--format", "json")[:2] == clean and run(d, "--format", "json", args=SINCE)[:2] == clean_since and run(d, "--format", "json", args=AUDIT)[:2] == clean_audit and not os.listdir(tmp), "the repository is whole again, and no temporary file stayed")

# 7. Settings of git, half of them with a program as the value.
keys = sorted({k for k in git(good, "help", "-c").split() if "*" not in k and "<" not in k and "." in k})
random.shuffle(keys); wrong, tried, refused = [], 0, 0
if os.path.exists(marker): os.remove(marker)
end = time.time() + 2 * budget
for k in keys:
    if time.time() > end: break
    v = random.choice(["true", "0", "", "x", "never", "1k"]) if tried % 2 else program
    e = {"GIT_CONFIG_COUNT": "1", "GIT_CONFIG_KEY_0": k, "GIT_CONFIG_VALUE_0": v}
    a, right = random.choice([(("main", "f"), want["json"]), (SINCE, want_since), (AUDIT, want_audit)])
    r = run(good, "--format", "json", env=e, args=a); tried += 1
    if r[0] == 2 and r[2].strip(): refused += 1
    elif r[:2] != right: wrong.append((k, v, r[0], r[2][:100]))
check(not wrong and not os.path.exists(marker), f"{tried} of {len(keys)} settings of git, {refused} refused {wrong[:3]}" + (open(marker).read() if os.path.exists(marker) else ""))

# 8. Little memory.
if not MAC:
    seen = []
    big = repo("memory", {"a.txt": "1\n"}, {"a.txt": b"some text\n" * 3_000_000})
    whole = run(big, "--format", "json")[:2]; whole_audit = run(big, "--format", "json", args=AUDIT)[:2]
    for mb in (30, 60, 90, 120, 200, 400, 1200):
        if WIN: prefix = (sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "limit.py"), str(mb))
        else: prefix = ("bash", "-c", f"ulimit -v {mb * 1024}; exec \"$@\"", "x")
        r = run(big, "--format", "json", prefix=prefix); seen.append((mb, r[0]))
        r2 = run(big, "--format", "json", prefix=prefix, args=AUDIT)
        if not (r2[:2] == whole_audit or (r2[0] == 2 and r2[2].strip()) or (r2[0] == 127 and not WIN)): check(False, f"{mb} MB of memory for a history: {r2[0]} {r2[2][:200]}")
        if not (r[:2] == whole or (r[0] == 2 and r[2].strip()) or (r[0] == 127 and not WIN)): check(False, f"{mb} MB of memory: {r[0]} {r[2][:200]}")
    check(any(c == 2 for _, c in seen) and any(c == whole[0] for _, c in seen), f"little memory, exit codes {seen}")

# 9. Stopped in the middle.
def processes():
    if WIN: out = subprocess.run(["powershell", "-NoProfile", "-Command", "Get-CimInstance Win32_Process | Where-Object {$_.Name -in 'git.exe','rsunseen.exe'} | ForEach-Object { \"$($_.ProcessId) $($_.CommandLine)\" }"], capture_output=True, text=True).stdout
    else: out = subprocess.run(["ps", "-axo", "pid,command"], capture_output=True, text=True).stdout
    return [l for l in out.splitlines() if work in l.replace("/", os.sep) and "python" not in l and "/bash" not in l and ("diff-tree" in l or "cat-file" in l or "check-attr" in l or "ls-tree" in l or l.split()[1].endswith("rsunseen"))]
d = repo("stopped", {"a.txt": "1\n", "a.js": "1\n"}, {"a.txt": b"some text\n" * 2_000_000, "a.js": "2\n", ".gitattributes": "\n" * 3000 + "a.js linguist-generated\n"})
t = run(d, args=SINCE)[3]; before = snap(d, home); left, stopped, stayed = [], 0, {}
for i in range(60):
    wipe()
    p = subprocess.Popen([exe, "--repo", d, *(AUDIT if i % 4 == 3 else SINCE if i % 2 else ("main", "f"))], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=base_env, cwd=work)
    time.sleep(t * (i + .5) / 60)
    how = signal.SIGTERM if WIN else [signal.SIGKILL, signal.SIGTERM, signal.SIGINT][i // 2 % 3]
    if p.poll() is None: stopped += 1; p.send_signal(how)
    try: p.wait(30)
    except subprocess.TimeoutExpired: check(False, f"stopped by {how}, and it did not end in 30 s"); p.kill()
    if not WIN and p.wait() not in (0 if i % 4 == 3 else 1, -how): check(False, f"stopped by {how}, exit code {p.returncode}")
    p.wait()
    if os.listdir(tmp): stayed[how.name] = stayed.get(how.name, 0) + 1
time.sleep(3); left = processes()
check(stopped > 5 and not left and not changes(before, snap(d, home)), f"stopped {stopped} times in {t:.1f} s, processes left {left[:3]}")
print("        folders left among the temporary files, by signal:", stayed); check(WIN or not set(stayed) - {"SIGKILL"}, "only a program that is killed leaves one")
r = run(d); check(r[0] == 1, "it works after that")
if WIN:  # Ctrl+C reaches only a console of its own
    stayed = seen = 0
    for i in range(20):
        wipe()
        p = subprocess.Popen([exe, "--repo", d, *SINCE], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=base_env, cwd=work, creationflags=subprocess.CREATE_NEW_PROCESS_GROUP)
        time.sleep(t * (i + .5) / 20)
        if p.poll() is None: seen += bool(os.listdir(tmp)); p.send_signal(signal.CTRL_BREAK_EVENT)
        p.wait(); stayed += bool(os.listdir(tmp))
    check(not stayed, f"stopped with Ctrl+Break, {seen} times while there was a folder, {stayed} stayed")
print(f"{failed} failed"); sys.exit(1 if failed else 0)
