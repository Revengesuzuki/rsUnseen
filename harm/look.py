# Writes down every file in some folders, or prints what is different now.
import hashlib, json, os, stat, sys
how, to, dirs = sys.argv[1], sys.argv[2], sys.argv[3:]
out = {}
for top in dirs:
    for d, ds, fs in os.walk(top):
        if top != dirs[0] and d.count(os.sep) + d.count("/") * (os.sep != "/") - top.count(os.sep) - top.count("/") * (os.sep != "/") >= 3: ds.clear()  # the home folder is large
        for n in [""] + fs:
            p = os.path.join(d, n) if n else d
            try:
                s = os.lstat(p); h = ""
                if stat.S_ISREG(s.st_mode) and (top == dirs[0] or s.st_size < 1 << 20): h = hashlib.sha256(open(p, "rb").read()).hexdigest()
                out[p] = [s.st_mode, s.st_size if n else 0, h] + ([s.st_mtime_ns] if top == dirs[0] else [])
            except OSError: pass
if how == "before": json.dump(out, open(to, "w")); print(len(out), "files and folders")
else:
    old = json.load(open(to)); diff = [p for p in sorted(set(out) | set(old)) if out.get(p) != old.get(p)]
    mine = [p for p in diff if p.startswith(dirs[0])]
    print(len(old), "before,", len(out), "now,", len(mine), "changed in the project,", len(diff) - len(mine), "in the home folder:")
    print("\n".join(diff[:60])); sys.exit(1 if mine else 0)
