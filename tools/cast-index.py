import sys,re,pathlib
root=pathlib.Path(sys.argv[1])
casts={}
names={'MIK':0,'RIN':1,'LEN':2,'LUK':3,'NER':4,'HAK':5,'KAI':6,'MEI':7,'SAK':8,'TET':9}
files=sorted(root.glob('*/rom/*pv_db*.txt'),key=lambda p:('EdenProject_Core' in str(p),'English Lyrics' in str(p)))
for path in files:
    for pv,slot,k,v in re.findall(r'^pv_(\d+)\.performer\.([0-5])\.(chara|pv_costume)=([^\s]+)',path.read_text(encoding='utf-8-sig',errors='replace'),re.M):
        key=int(pv),int(slot)
        entry=casts.setdefault(key,[-1,1])
        if k=='chara':entry[0]=names.get(v[:3],-1)
        elif v.isdigit():entry[1]=int(v)
out=[f'{{{pv},{slot},{singer},{cos}}},' for (pv,slot),(singer,cos) in sorted(casts.items()) if singer>=0]
pathlib.Path('build/FCast.inc').write_text('\n'.join(out)+'\n')
print(len(out),casts.get((213,0)),casts.get((625,0)))
