# reads "repo pr old new" lines from since_pushes.txt: since_real.py <rsunseen> <folder of bare clones> <list>
# reads "repo pr old new" lines, compares --since with what plain git says about the same commits
import subprocess,sys,json,time
exe,root,lst=sys.argv[1:4]
def g(d,*a):
    r=subprocess.run(['git','-C',d,'--no-replace-objects',*a],capture_output=True); return r.stdout.decode('utf8','replace') if r.returncode==0 else None
def tree(d,c): return {l.split('\t',1)[1]:l.split('\t')[0] for l in g(d,'ls-tree','-r','-z',c).split('\0') if l}
def diff(a,b): return {p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}
tot=dict(tried=0,moved=0,empty=0,conflict=0,files=0,compare=0,extra=0,missing=0,err=0,gone=0,samepatch=0); worst=0; rows=[]
for line in open(lst):
    repo,pr,old,new=line.split(); d=f"{root}/{repo.split('/')[1]}.git"
    ok=all(g(d,'cat-file','-e',c+'^{commit}') is not None or g(d,'fetch','-q','origin',c) is not None for c in(old,new))
    if not ok: tot['gone']+=1; continue
    base='HEAD'
    if g(d,'merge-base','--is-ancestor',new,'HEAD') is not None:
        m=g(d,'rev-list','--ancestry-path','--merges','--reverse',new+'..HEAD').split()
        if not m: tot['gone']+=1; continue
        base=m[0]+'^1'
    t=time.time(); r=subprocess.run([exe,'--repo',d,'--since',old,'--format','json',base,new],capture_output=True); t=time.time()-t; worst=max(worst,t)
    if r.returncode==2: tot['err']+=1; print('error',repo,pr,r.stderr.decode()[:200]); continue
    j=json.loads(r.stdout); b1=j['base']; b0=g(d,'merge-base',base,old).split()[0]
    tb0,tb1,to,tn=(tree(d,c) for c in(b0,b1,old,new)); main=diff(tb0,tb1); author=diff(tb0,to)|diff(tb1,tn); two=diff(to,tn)
    got={x for f in j['since_files'] for x in(f['path'],f.get('old_path',f['path']))}
    tot['tried']+=1; tot['moved']+=b0!=b1; tot['empty']+=not got; tot['conflict']+=any(f['both'] for f in j['since_files']); tot['files']+=len(j['since_files']); tot['compare']+=len(two)
    ex=got-author; mi={p for p in author-main if to.get(p)!=tn.get(p)}-got
    if ex: tot['extra']+=1; print('extra',repo,pr,old[:10],new[:10],sorted(ex)[:4])
    if mi: tot['missing']+=1; print('missing',repo,pr,old[:10],new[:10],sorted(mi)[:4])
print(tot,'worst %.1f s'%worst)
