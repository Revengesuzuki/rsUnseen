# compares rsunseen --audit with the report of each change (oracle output) and a list of names of its own
import json,subprocess,sys,re
exe,d,fast=sys.argv[1:4]
g=lambda *a:subprocess.run(['git','-C',d,*a],capture_output=True).stdout.decode('utf8','surrogateescape')
A=json.loads(subprocess.run([exe,'--repo',d,'--audit','--format','json','HEAD'],capture_output=True).stdout.decode('utf8','surrogateescape'))
reports=[]
txt=open(fast,encoding='utf8',errors='surrogateescape').read()
for m in re.finditer(r'^(\d+) ([0-9a-f]{40}) (\{\n.*?^\})$',txt,re.S|re.M): reports.append((m[2],json.loads(m[3])))
tree={}
for l in g('ls-tree','-r','-z','HEAD').split('\0'):
    if l: tree[l.split('\t',1)[1]]=l.split()[0::2][0:1]+[l.split('\t')[0].split()[2]]
log=g('log','--first-parent','--diff-merges=first-parent','--format=%x01%H','--raw','-z','-M','--no-abbrev','-l1000','HEAD')
steps={}
for part in log.split('\x01')[1:]:
    f=part.split('\0'); h=f[0].strip(); f=[x.lstrip('\n') for x in f[1:]]; i=0; L=[]
    while i<len(f):
        if not f[i].startswith(':'): i+=1; continue
        st=f[i].split()[-1]; n=2 if st[0] in 'RC' else 1; L.append((f[i].split(),f[i+1:i+1+n])); i+=1+n
    steps[h]=L
now={p:p for p in tree}; want={}; unseen=0
for h,r in reports:
    ch={x[1][-1]:x[0] for x in steps[h]}; some=False
    for it in r['items']:
        c=ch[it['path']]
        if it['kind']=='deleted' or (it['kind']=='past-limit' and c[2]==c[3]): continue
        some=True
        if it['path'] in now: want.setdefault(now[it['path']],[]).append((h,it['kind'],it['path'],c[3],c[1] if not it['proof'].startswith('its name') else 'name'))
    unseen+=some
    new=dict(now)
    for c,p in steps[h]:
        if c[4][0] in 'AR': new.pop(p[-1],None)
    for c,p in steps[h]:
        if c[4][0]=='R' and p[1] in now: new[p[0]]=now[p[1]]
    now=new
got={f['path']:sorted((i['commit'],i['kind'],i['path']) for i in f['items']) for f in A['files']}
bad=0; dropped=0
for p,v in want.items():
    mode,idn=tree[p]
    w=sorted((h,k,q) for h,k,q,i,m in v if (m==mode if k=='executable' else k=='characters' or m[:3]==mode[:3]))
    a=got.get(p,[])
    w2=[x for x in w if x[1]!='characters']; a2=[x for x in a if x[1]!='characters']
    for h,k,q,i,m in v:
        if k=='characters' and i==idn and m!='name' and (h,k,q) not in a: bad+=1; print('LOST',p,h)
    if w2!=a2: bad+=1; print('DIFF',p,w2[:3],a2[:3])
    dropped+=len(w)-len(a)
    if p in got:
        f=next(f for f in A['files'] if f['path']==p); top=f['items'][0]
        if f['same']!=any(h==top['commit'] and i==idn for h,_,_,i,_ in v): bad+=1; print('SAME',p)
bad+=len(set(got)-set(want))+(unseen!=A['unseen_changes'])+(len(reports)!=A['changes'])
print(d.split('/')[-1],'changes',len(reports),'unseen',unseen,'files',len(got),'wrong',bad,'characters or types over',dropped)
