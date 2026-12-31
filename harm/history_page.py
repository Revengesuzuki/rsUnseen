# every line on the page of a history against git
import json,subprocess,sys,re,html
exe,d=sys.argv[1:3]
run=lambda *a:subprocess.run(a,capture_output=True).stdout
A=json.loads(run(exe,'--repo',d,'--audit','--format','json','HEAD').decode('utf8','surrogateescape'))
P=run(exe,'--repo',d,'--audit','--all','--format','html','HEAD').decode()
ds=re.findall(r'<details.*?</details>',P,re.S); bad=0; lines=0; skipped=0
print(len(ds),len(A['files']),end=' ')
bad+=len(ds)!=len(A['files'])
def un(t):
    t=re.sub(r'<mark>\\x([0-9a-f]{2})</mark>',lambda m:'&#%d;'%int(m[1],16),t); t=re.sub(r'<mark>\\u([0-9a-f]{4})</mark>',lambda m:'&#%d;'%int(m[1],16),t); t=re.sub(r'<mark>\\u\{([0-9a-f]+)\}</mark>',lambda m:'&#%d;'%int(m[1],16),t)
    t=re.sub(r'</?b>','',t); return re.sub(r'&#(\d+);',lambda m:chr(int(m[1])),t).replace('&lt;','<').replace('&gt;','>').replace('&quot;','"').replace('&amp;','&')
for x,f in zip(ds,A['files']):
    i=f['items'][0]; name=un(re.search(r'<summary><code>(.*?)</code>',x,re.S)[1])
    if name!=f['path'] and not re.search('[^ -~]',f['path']): bad+=1; print('NAME',name,f['path'])
    if '<i>' in x or '<u>' in x or 'no text' in x or i['kind'] in('binary','submodule','file-type') or any(k['kind']=='characters' for k in f['items']): skipped+=1; continue
    rows=re.findall(r'<tr class=([arc])><td>(\d*)<td>(\d*)<td>[+-]?<td>(.*?)\n(?=<tr|</table>)',x,re.S)
    diff=run('git','-C',d,'--attr-source=4b825dc642cb6eb9a060e54bf8d69288fbee4904','diff-tree','-p','-M','-r','--diff-algorithm=myers','--indent-heuristic',i['parent'],i['commit']).decode('utf8','surrogateescape')
    want=[]; on=body=False
    for l in diff.split('\n')[:-1]:
        if l.startswith('diff --git '): body=False; on=None
        elif not body and l.startswith(('+++ ','--- ','rename to ')) and on is None:
            q=l.split(' ',1)[1] if not l.startswith('rename') else 'b/'+l[10:]
            q=q.rstrip('\t')
            if q.startswith('"'): q=q[1:-1].encode().decode('unicode_escape').encode('latin1').decode('utf8','surrogateescape')
            if q=='b/'+i['path']: on=True
            elif q.startswith('b/'): on=False
        elif l.startswith('@@ '): body=True
        elif body and on and l[:1] in '+- ' and l: want.append(({'+':'a','-':'r',' ':'c'}[l[0]],l[1:].rstrip('\r')))
    got=[(k,un(t).rstrip('\r')) for k,_,_,t in rows]; lines+=len(got)
    if got!=want: bad+=1; print('LINES',f['path'],i['commit'][:10],len(got),len(want),next(((a,b) for a,b in zip(got,want) if a!=b),''))
print(d.split('/')[-1],'lines',lines,'not compared',skipped,'wrong',bad)
