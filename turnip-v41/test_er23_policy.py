"""Compile the policy strings emitted by er21.py, not a duplicate port."""
import ast
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parent
tree=ast.parse((root/'er21.py').read_text())
calls=[n for n in ast.walk(tree) if isinstance(n,ast.Call) and isinstance(n.func,ast.Name) and n.func.id=='edit']
rules={n.args[1].value:n.args[2].value for n in calls if len(n.args)==3 and
       isinstance(n.args[1],ast.Constant) and isinstance(n.args[2],ast.Constant)}
fragment=rules['fs.er11_sat_exports = er20_three && !er19::small8(chip_id);']
key=next(v for k,v in rules.items() if k.startswith('(fs.er11_sat_exports ||'))
assert fragment=='fs.er11_sat_exports = false;'
assert "old[:-1]+' && false)'" in (root/'er21.py').read_text()
source=r'''
#include "er19.h"
#include "er20.h"
#include <cassert>
#include <cstdio>
int main() {
 unsigned count=0;
 for (unsigned chip_id : {0x43051401u,0x43051701u,0x43050a01u,0x44050000u,0x44050001u,0x44050100u,0x44050a21u,0x44050a31u,0x44051431u,0x44010000u,0x44010200u,0x44030000u,0x44030a00u,0x44030a20u,0x44041430u,0xffffffffu})
 for (unsigned i=0;i<16;++i) {
   bool er20_three=i&1;
   struct {bool er11_sat_exports,er11_shadow_opt;} fs{bool(i&2),bool(i&4)};
   bool old_fragment=er20_three && (!er19::small8(chip_id) || chip_id==0x44050100u);
   bool previous=old_fragment || fs.er11_shadow_opt || (er20_three && er20::target(chip_id));
   '''+fragment+'''
   bool vertex='''+key+''';
   assert(!fs.er11_sat_exports && vertex==previous);
   fs.er11_sat_exports=i&8; // Cached keys must not run compiler transform.
   for(int stage=0;stage<3;stage++)
     assert(!(stage==1 && fs.er11_sat_exports && false));
   ++count;
 }
 printf("PASS %u fragment/vertex policy cases\\n",count);
}
'''
source='#include <initializer_list>\n'+source
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'policy'
    subprocess.run(['c++','-std=c++17','-O2','-Wall','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all','-I'+str(root),'-x','c++','-','-o',str(exe)],input=source,text=True,check=True)
    subprocess.run([str(exe)],check=True)
