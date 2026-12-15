from pathlib import Path
import zipfile,hashlib,struct,json,subprocess
from elftools.elf.elffile import ELFFile
files=[open(p,'rb') for p in ('r8.so','r11.so')]
a,b=map(ELFFile,files)
for s,t in zip(a.iter_segments(),b.iter_segments()):
 assert (s['p_type'],s['p_vaddr'],s['p_flags'],s['p_align'])==(t['p_type'],t['p_vaddr'],t['p_flags'],t['p_align'])
 if t['p_type']=='PT_LOAD':
  assert (t['p_offset']-t['p_vaddr'])%16384==0
  assert t['p_filesz']<=t['p_memsz']
  if t['p_flags']&2:assert s.data()==t.data()
for s,t in zip(a.iter_sections(),b.iter_sections()):
 assert s.name==t.name and s['sh_addr']==t['sh_addr']
 if s.name not in ['.text','.rodata']:assert s.data()==t.data(),s.name
old=bytearray(Path('r8.so').read_bytes())
new=Path('r11.so').read_bytes()
for addr,target in [(0x465210,0x7bd400),(0x465804,0x7bd560)]:
 pos=addr-16384
 instr=struct.unpack_from('<I',new,pos)[0]
 assert instr>>26==5 and addr+4*(instr&0x3ffffff)==target
 old[pos:pos+4]=new[pos:pos+4]
assert old[0x3ae2e0:0x7b81f0]==new[0x3ae2e0:0x7b81f0]
assert new[0x7b9400:0x7b9400+696]==Path('fast.bin').read_bytes()
with zipfile.ZipFile(next(Path().glob('*R11.zip'))) as z:
 assert z.testzip() is None
 m=json.loads(z.read('meta.json'))
 assert z.read(m['libraryName'])==new
 assert len(z.namelist())==2
print('R11 ELF: load segments congruent at 16 KiB, same virtual addresses, RW contents unchanged, exactly two branch changes in original RX, ZIP verified.')
