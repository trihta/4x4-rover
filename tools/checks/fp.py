import re,sys,json
def parse(path):
    s=open(path).read()
    # tokenise s-expr
    tok=re.findall(r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()]+',s)
    def build(i):
        out=[];
        while i<len(tok):
            t=tok[i]
            if t=='(':
                sub,i=build(i+1); out.append(sub)
            elif t==')': return out,i+1
            else: out.append(t.strip('"') if t.startswith('"') else t); i+=1
        return out,i
    tree,_=build(0); return tree[0]
def find(n,key): return [c for c in n if isinstance(c,list) and c and c[0]==key]
def fps(path):
    t=parse(path); res=[]
    for f in find(t,'footprint'):
        at=find(f,'at')[0]; x,y=float(at[1]),float(at[2]); r=float(at[3]) if len(at)>3 else 0
        props={p[1]:p[2] for p in find(f,'property')}
        for t in find(f,'fp_text'):
            if t[1]=='reference': props.setdefault('Reference',t[2])
            if t[1]=='value': props.setdefault('Value',t[2])
        layer=find(f,'layer')[0][1]
        pads=[]
        for p in find(f,'pad'):
            pat=find(p,'at')[0]; net=find(p,'net'); 
            pads.append(dict(n=p[1],x=float(pat[1]),y=float(pat[2]),net=net[0][2] if net else None))
        res.append(dict(ref=props.get('Reference'),val=props.get('Value'),fp=f[1],x=x,y=y,r=r,layer=layer,pads=pads))
    return res
if __name__=='__main__':
    for f in fps(sys.argv[1]):
        print(f['ref'],f['val'],f['fp'].split(':')[-1],round(f['x'],1),round(f['y'],1),f['r'],' '.join(f"{p['n']}={p['net']}" for p in f['pads']))
