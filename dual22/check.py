"""Run from repository root after applying the dual22 patches."""
from pathlib import Path
import tempfile, subprocess
d = Path("patches-arena-2026-12-31/dual19")
s = (d/"mpss-dual19.c").read_text()
t = (d/"map-test.c").read_text()
t = (t[:t.index("static unsigned map_pending")] +
     s[s.index("static unsigned map_pending"):s.index("static void\nuim_receive(")] +
     s[s.index("static bool map_data_ready"):s.index("static volatile bool wds_bind_sent")] +
     t[t.index("static int qrtr_send(unsigned p,"):t.index("int main(void)")])
t = t.replace("#define PE_parse_boot_argn(a,b,c) ((void)0)", "static unsigned mode;\n#define PE_parse_boot_argn(a,b,c) (*(b)=mode)")
t = t.replace('scenario!=9 && !strcmp(s,"modem_data_off")','!strcmp(s,scenario==0?"modem_data_off":"modem_map_data")')
t = t.replace("i==changes++", "i==changes++ + (scenario==3)")
t += """
int main(void){
 for(scenario=0;scenario<6;scenario++){
  map_pending=map_seq=changes=writes=map_step=0;
  pair=scenario<2?12:21;
  gw[0]=0;gw[1]=scenario==3?65535:256;
  mode=scenario==4?3:scenario==5?4:2;
  assert(!map_data_ready());
  bool ok=map_run(mode);
  assert(ok==(scenario!=1 && scenario!=4));
  assert(writes==(scenario==0));
  assert(changes==(scenario==0?2:scenario==3?1:0));
  assert(!map_data_ready());
  map_step=ok?5:91;
  assert(map_data_ready()==(ok && scenario!=0));
 }
 puts("6 mapping and data gate cases passed");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/"test"
    subprocess.run(["gcc","-x","c","-Wall","-Wextra","-Werror","-fsanitize=address,undefined","-no-pie","-o",exe,"-"],input=t,text=True,check=True)
    subprocess.run([exe],check=True)
