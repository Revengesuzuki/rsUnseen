# the trial before --since: since_try.py <bare clone> <seed> <count>
import subprocess,sys,random,os
def g(d,*a,inp=None,ok=(0,)):
    r=subprocess.run(['git','-C',d,*a],input=inp,capture_output=True)
    if r.returncode not in ok: return None
    return r.stdout.decode('utf8','replace')
env=dict(os.environ)
def mt(d,base,a,b):
    r=subprocess.run(['git','-C',d,'-c','merge.conflictStyle=merge','merge-tree','--write-tree','-z','--name-only','--merge-base='+base,a,b],capture_output=True)
    p=r.stdout.decode('utf8','replace').split('\0')
    if r.returncode not in(0,1): return None,r.stderr[:200]
    return p[0],r.returncode
random.seed(int(sys.argv[2])); N=int(sys.argv[3]); d=sys.argv[1]
log=g(d,'log','--first-parent','--no-merges','--format=%H','-n','4000','HEAD').split()
n=clean=wrong=conf=skip=0; two=[]; 
while n<N:
    c=random.choice(log); k=random.choice([5,20,60,200,600])
    old=g(d,'rev-parse','-q','--verify',f'{c}~{k+1}'); 
    if not old: continue
    B0=old.strip(); B1=g(d,'rev-parse',c+'^').strip()
    X0,s=mt(d,B1,c,B0)          # the change carried back to the old base
    if X0 is None or s: skip+=1; continue
    if not g(d,'diff-tree','-r','--name-only',B0,X0): continue
    x0=g(d,'commit-tree',X0,'-p',B0,'-m','x').strip()
    n+=1
    T,s=mt(d,B0,x0,B1)
    if s: conf+=1
    diff=g(d,'diff-tree','-r','--name-only',T,c+'^{tree}').split('\n')[:-1]
    two.append(len(g(d,'diff-tree','-r','--name-only',x0,c).split('\n'))-1)
    if diff and not s: wrong+=1; print('  wrong',c[:10],k,diff[:3])
two.sort()
print(d,'tried',n,'conflict',conf,'clean but not empty',wrong,'not carried back',skip,'| two-dot files median',two[len(two)//2],'max',two[-1])
