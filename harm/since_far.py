# compares two builds of rsunseen --since on made up force pushes: since_far.py <old> <new> <bare clone> <seed> <count>
import subprocess,sys,random,time
src=open('since_try.py').read().split("random.seed(int")[0]; exec(src)
a,b,d,seed,N=sys.argv[1:6]; random.seed(int(seed)); N=int(N)
log=g(d,'log','--no-merges','--format=%H','-n','6000','HEAD').split(); n=bad=both=files=0; t=[0,0]
while n<N:
    c=random.choice(log); o=random.choice(log[:6000]); k=random.choice([10,100,800,2500])
    B1=(g(d,'rev-parse','-q','--verify',c+'^') or '').strip(); B0=(g(d,'rev-parse','-q','--verify',f'{c}~{k}') or '').strip()
    if not B0 or not B1: continue
    # old: the same change on an older base, with whatever conflicts it gives, and a second change
    X,s=mt(d,B1,c,B0)
    if X is None: continue
    x=g(d,'commit-tree',X,'-p',B0,'-m','x').strip()
    r=[]
    for i,e in enumerate((a,b)):
        t0=time.time(); r.append(subprocess.run([e,'--repo',d,'--since',x,'--format','html','--all',B1,c],capture_output=True)); t[i]+=time.time()-t0
    n+=1; both+=b'base branch changed the same' in r[1].stdout; files+=r[1].stdout.count(b'<details')
    if (r[0].returncode,r[0].stdout)!=(r[1].returncode,r[1].stdout): bad+=1; print(d,c[:10],k,r[0].returncode,r[1].returncode,len(r[0].stdout),len(r[1].stdout),r[1].stderr[:200]); open(f'/tmp/f{bad}a','wb').write(r[0].stdout); open(f'/tmp/f{bad}b','wb').write(r[1].stdout)
print(d,n,'compared',bad,'different',both,'with a conflict',files,'files, s each %.2f %.2f'%(t[0]/n,t[1]/n))
