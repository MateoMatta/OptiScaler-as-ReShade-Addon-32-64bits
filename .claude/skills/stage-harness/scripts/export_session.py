# usage: export_session.py <session.jsonl> <outdir>   same format as the earlier exports: user/assistant text + tool names
import json,sys,os,re
src,out=sys.argv[1:3]; LIM=900_000
os.makedirs(out,exist_ok=True)
blocks=[];bad=0;seen=set()
for line in open(src,encoding='utf-8'):
    try:o=json.loads(line)
    except Exception: bad+=1;continue
    if o.get('type') not in('user','assistant') or o.get('isSidechain'):continue
    u=o.get('uuid')
    if u in seen:continue
    seen.add(u)
    c=o.get('message',{}).get('content');parts=[]
    if isinstance(c,str):parts=[c]
    else:
        for b in c or []:
            t=b.get('type')
            if t=='text':parts.append(b['text'])
            elif t=='tool_use':
                d=(b.get('input') or {}).get('description')
                parts.append(f"`[herramienta: {b['name']}]`"+(f" {d}" if d else ''))
            elif t=='image':parts.append('`[imagen]`')
    parts=[p for p in parts if p.strip()]
    if not parts:continue
    who='Usuario' if o['type']=='user' else 'Claude'
    blocks.append(f"### {who} ({o.get('timestamp','')})\n\n"+"\n\n".join(parts)+"\n\n")
files=[[]];n=0
for b in blocks:
    s=len(b.encode())
    if n+s>LIM and files[-1]:files.append([]);n=0
    files[-1].append(b);n+=s
tot=0
for i,f in enumerate(files,1):
    t=''.join(f)
    p=os.path.join(out,f'conversacion-claude-code-parte-{i:02d}.md')
    open(p,'w',encoding='utf-8',newline='\n').write(t);tot+=t.count('\n### ')+1
    print(p,len(t.encode()))
sec=re.findall(r'(gh[pousr]_[A-Za-z0-9]{20,}|github_pat_\w{20,}|sk-ant-[\w-]{10,}|AKIA[0-9A-Z]{16})',''.join(blocks))
print('blocks',len(blocks),'bad_lines',bad,'secrets',len(sec))
