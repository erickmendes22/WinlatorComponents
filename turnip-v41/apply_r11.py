import hashlib,json,zipfile,struct,pathlib
P=pathlib.Path
lib='libvulkan_freedreno.so'
z=zipfile.ZipFile(next(P('.').glob('*R8.zip')))
b=bytearray(z.read(lib))
assert hashlib.sha256(b).hexdigest()=='c59885e2015c8e94ec54072cc12fc69e89ed7e75cf2b1cf958351692afc9e8c6'
get=lambda pos:struct.unpack_from('<Q',b,pos)[0]
put=lambda pos,value:struct.pack_into('<Q',b,pos,value)
cut=0x7b81f0
size=16384
code=P('fast.bin').read_bytes()
assert len(code)==824
# Preserve original addresses; extra file page separates RX from data.
# Keep TLS NOBITS at its original offset and outside the code.
start=0x7bd400-0x4000
assert start>=cut+0x11d0 and start+len(code)<0x7bC000
ph=get(32);sh=get(40)
assert get(ph+2*56+8)==0x3ae2e0
for off in range(ph,ph+11*56,56):
 typ=struct.unpack_from('<I',b,off)[0]
 if get(off+8)>=cut and typ!=7:put(off+8,get(off+8)+size)
 if off==ph+2*56:
  for k in (32,40):put(off+k,start+len(code)-get(off+8))
for i in range(struct.unpack_from('<H',b,60)[0]):
 a=sh+i*64
 if get(a+24)>=cut and i!=18:put(a+24,get(a+24)+size)
put(40,sh+size)
b[cut:cut]=bytes(size)
b[start:start+len(code)]=code
for a,t in [(0x465210,0x7bd400),(0x465804,0x7bd5a0)]:
 assert struct.unpack_from('<I',b,a-0x4000)[0]==0xb85e82c8
 struct.pack_into('<I',b,a-0x4000,0x14000000+((t-a)//4))
assert b.count(b'Turnip A%uxx R8: cb=')==1
b=b.replace(b'Turnip A%uxx R8: cb=',b'Turnip A%uxx R12:cb=')
meta=json.loads(z.read('meta.json'))
meta.update(name=meta['name'].replace('R8','R12'),packageVersion='R12',description='R11 with direct single-format storage encoder for mixed templates. Original storage descriptors, compute rebind, synchronization and compiler. Experimental.')
P('r12.so').write_bytes(b)
P('r8.so').write_bytes(z.read(lib))
with zipfile.ZipFile('Turnip_V41_Patched_A7xx_A8xx_Boost_R12.zip','w',8) as out:
 out.writestr('meta.json',json.dumps(meta,indent=2))
 out.writestr(lib,b)
print(hashlib.sha256(b).hexdigest())
assert hashlib.sha256(b).hexdigest() == '1631ff71433dbed99c0820140fdc8d701ff043f9495258d48d3b75a7ebfe66de'
target=next(P('.').glob('*R12.zip'))
with zipfile.ZipFile(target) as archive:
    assert archive.testzip() is None and set(archive.namelist())=={lib,'meta.json'}
    P('install').mkdir(exist_ok=True)
    for name in archive.namelist():
        (P('install')/name).write_bytes(archive.read(name))
P('SHA256SUMS').write_text(''.join(hashlib.sha256(p.read_bytes()).hexdigest()+'  '+str(p)+'\n'
    for p in [target,P('install')/lib,P('install/meta.json'),P('fast.bin')]))
