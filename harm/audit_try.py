# the trial before audit: audit_try.py <rsunseen> <bare clone> <count>
# last N merged changes of a project: what the page left out, and how much of it is still in the project today
import subprocess,sys,json,collections,time
from concurrent.futures import ThreadPoolExecutor
exe,d,N=sys.argv[1],sys.argv[2],int(sys.argv[3])
def g(*a): return subprocess.run(['git','-C',d,*a],capture_output=True).stdout.decode('utf8','replace')
revs=[l.split() for l in g('log','--first-parent','-n',str(N),'--format=%H %P','HEAD').splitlines()]
head={l.split('\t',1)[1]:l.split()[2] for l in g('ls-tree','-r','-z','HEAD').split('\0') if l}
def one(x):
    c,*p=x
    if not p: return x,None
    r=subprocess.run([exe,'--repo',d,'--format','json',p[0],p[1] if len(p)>1 else c],capture_output=True)
    return x,json.loads(r.stdout) if r.returncode<2 else None
t=time.time(); kinds=collections.Counter(); ch=collections.Counter(); alive=collections.defaultdict(set); err=note=bad=0
with ThreadPoolExecutor(3) as ex:
    for x,j in ex.map(one,revs):
        if not j: bad+=1; continue
        if j['items']: ch['with something']+=1
        for i in j['items']:
            err+=i['error']; note+=i['notice']; kinds[i['kind']]+=1
            if i['path'] in head and i['kind'] not in('deleted',): alive[i['kind']].add(i['path'])
print(d.split('/')[-1],len(revs),'changes',dict(ch),'errors',err,'notices',note,'failed',bad,'%.0f s'%(time.time()-t)); print('   items',dict(kinds)); print('   files alive',{k:len(v) for k,v in alive.items()}); print('   e.g.',{k:sorted(v)[:4] for k,v in alive.items()})
