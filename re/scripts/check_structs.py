import json,glob,re,collections,sys
docs={f[-6]:json.load(open(f)) for f in sorted(glob.glob('structs/?.json'))}
base={'void':0,'char':1,'uchar':1,'byte':1,'short':2,'ushort':2,'int':2,'uint':2,'long':4,'ulong':4,'word':2,'dword':4,'bool':1,'float':4,'double':8,'undefined1':1,'undefined2':2,'undefined4':4,'undefined':2}
sizes={}
for k,d in docs.items():
    for s in d.get('structs',[]):
        if s['name'] in sizes: print("DUP STRUCT",s['name'],k)
        sizes[s['name']]=s['size']
def size(t):
    dims=[int(x) for x in re.findall(r'\[(\d+)\]',t)]; t=re.sub(r'\[\d+\]','',t).strip()
    toks=t.replace('*',' * ').split()
    b=' '.join(w for w in toks if w not in('*','far','near'))
    if b not in base and b not in sizes: return None
    n=base.get(b,sizes.get(b))
    far=False
    for w in toks:
        if w=='far': far=True
        elif w=='*': n=4 if far else 2; far=False
    for d in dims: n*=d
    return n
G=[]
for k,d in docs.items():
    for g in d.get('globals',[]):
        sz=size(g['type']) if g.get('type') else 1
        if sz is None: print("BAD TYPE",k,g); continue
        seg,off=g['address'].split(':'); G.append((seg,int(off,16),int(off,16)+sz,k,g['name'],g['type']))
    for p in d.get('params',[])+d.get('returns',[]):
        if size(p['type']) is None: print("BAD PTYPE",k,p)
    for s in d.get('structs',[]):
        for f in s['fields']:
            if size(f['type']) is None: print("BAD FTYPE",k,s['name'],f)
G.sort()
for a,b in zip(G,G[1:]):
    if a[0]==b[0] and b[1]<a[2]: print("OVERLAP %s:%04x-%04x %s %s %s  <->  %04x-%04x %s %s %s"%(a[0],a[1],a[2],a[3],a[4],a[5],b[1],b[2],b[3],b[4],b[5]))
names=collections.Counter(g[4] for g in G)
print("dup global names",[n for n,c in names.items() if c>1])
pk=collections.Counter((p['entry'],p['index']) for d in docs.values() for p in d.get('params',[]))
print("dup params",[p for p,c in pk.items() if c>1])
print({k:(len(d.get('structs',[])),len(d.get('globals',[])),len(d.get('params',[])),len(d.get('returns',[]))) for k,d in docs.items()})
