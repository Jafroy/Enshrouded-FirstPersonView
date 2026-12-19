"""Read-only validation of local Steam Fossilize v6 skinned pipeline variants.
Usage: python tools/check_head_shaders.py path/to/enshrouded.exe
The cache describes available pipelines, not which ones were bound in a frame.
"""
import pathlib,sys
import zlib,struct,collections,json
cache=pathlib.Path(sys.argv[1]).parents[2]/'shadercache/1203620/fozpipelinesv6/steamapp_pipeline_cache.foz'
data=cache.read_bytes()
def entries():
 i=16
 while i+56<=len(data):
  tag=int(data[i:i+24],16);name=data[i+24:i+40].decode()
  n,mode,c,size=struct.unpack_from('<4I',data,i+40)
  i+=56
  yield tag,name,mode,data[i:i+n],size
  i+=n
def unpack(mode,x):return zlib.decompress(x) if mode==2 else x
gp={}
for tag,key,mode,x,size in entries():
 if tag==6:
  j=json.loads(unpack(mode,x))['graphicsPipelines'][key]
  for stage in j['stages']:gp.setdefault(stage['module'],[]).append((stage['stage'],j['renderPass'][:5],len(j.get('colorBlendState',{}).get('attachments',[])),j.get('depthStencilState',{}).get('depthWriteEnable')))
def vi(i):
 z=bytearray()
 while i>=128:z.append((i&127)|128);i>>=7
 return bytes(z)+bytes([i])
def decode(d):
 v=s=0
 for a in d:
  v|=(a&127)<<s
  if a<128:yield v;v=s=0
  else:s+=7
def shaders(*nums):
 for tag,key,mode,x,size in entries():
  if tag!=4 or key not in gp:continue
  d=unpack(mode,x).split(b'\0',1)[1]
  if all(vi(i) in d for i in nums):
   w=list(decode(d))
   assert w[0]==0x07230203
   t=5;ops=[]
   while t<len(w):
    n=w[t]>>16;assert n
    ops.append([w[t]&65535]+w[t+1:t+n]);t+=n
   yield key,ops

def setup(ops):
 global cn,fields,vars,ptr,types
 cn={o[2]:o[3] for o in ops if o[0]==43}
 fields={(o[1],o[2]):o[4] for o in ops if o[0]==72 and o[3]==35}
 vars={o[2]:o[1] for o in ops if o[0]==59}
 ptr={o[1]:o[3] for o in ops if o[0]==32}
 types={o[1]:o[2:] for o in ops if o[0] in (28,29,30)}
def accesses(ops):
 setup(ops)
 ts=set(ty for ty,n in fields if n==16 and all(fields.get((ty,i))==off for i,off in ((4,44),(5,48),(7,68),(12,108),(15,120),(16,124))))
 if not ts:return []
 ta=ts.copy()
 for _ in range(3):ta.update(ty for ty,sub in types.items() if sub and sub[0] in ta)
 var=[v for v,t in vars.items() if ptr[t] in ta]
 ls=set()
 acc=[]
 for j,o in enumerate(ops):
  if o[0]==65 and o[3] in var and len(o)>6:acc.append((j,cn.get(o[6])))
  if o[0]==61 and o[1] in ts or o[0]==400 and o[3] in ls:ls.add(o[2])
  if o[0]==81 and o[3] in ls:acc.append((j,o[4]))
 return acc

def uses_camera_scale(ops, accesses):
 flags={ops[j][2] for j,n in accesses if n==4}
 parameters={ops[j][2] for j,n in accesses if n==5}
 labels={o[1]:j for j,o in enumerate(ops) if o[0]==248}
 for j,o in enumerate(ops):
  if o[0]!=199 or o[3] not in flags or cn.get(o[4])!=1:continue # BitwiseAnd
  test,merge,branch=ops[j+1:j+4]
  if test[0]!=171 or test[3]!=o[2] or cn.get(test[4])!=0:continue
  if merge[0]!=247 or branch[:2]!=[250,test[2]]:continue
  yes,no=labels[branch[2]],labels[branch[3]]
  xyz,mul,scalar=ops[yes+1],ops[yes+2],ops[no+1]
  if xyz[0]!=79 or xyz[3] not in parameters or xyz[4]!=xyz[3] or xyz[5:]!=[0,1,2]:continue
  if mul[0]==133 and mul[4]==xyz[2] and scalar[0]==142 and mul[3]==scalar[3]:return True
 return False

counts=collections.Counter()
for key,ops in shaders(124):
 if not any(stage in (1,128) for stage,*_ in gp[key]):continue
 a=accesses(ops)
 used={n for j,n in a}
 if 12 not in used:continue
 passes={(stage,colors,depth) for stage,_,colors,depth in gp[key]}
 for stage,colors,depth in passes:
  if colors==0:
   ok=depth and 0 in used and not used.intersection({4,5})
  else:
   ok=colors in (2,6) and uses_camera_scale(ops,a)
  if not ok:raise ValueError((key,stage,colors,depth,used))
  counts[colors]+=1
print('Verified skinned shader variants by color attachment count:',dict(counts))
if any(counts[i]==0 for i in [0,2,6]):raise ValueError('Incomplete cache')
