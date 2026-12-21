"""Run the same standalone WASI modules in headless Chrome, using a fresh profile."""
import base64
import csv
import io
import re
import subprocess
import sys
import tempfile
from pathlib import Path

chrome = sys.argv[1]
print(subprocess.check_output([chrome, '--version'], text=True).strip())
template = '''<!doctype html><meta charset="utf-8"><pre id="log"></pre><script>
const log = document.getElementById('log');
window.onerror=(message,url,line)=>{log.textContent="FAILED "+line+" "+message};
log.textContent="starting";
const bytes = Uint8Array.from(atob('BINARY'), c => c.charCodeAt(0));
const mod = new WebAssembly.Module(bytes);
let mem, output = '';
const view = () => new DataView(mem.buffer);
const put = (at,x) => view().setUint32(at,x,true);
const args = ['fff','ARG'];
const wasi = {
  args_sizes_get(n,s){put(n,args.length);put(s,args.join(' ').length+1);return 0},
  args_get(ptr,data){
    for(const arg of args){
      put(ptr,data);ptr+=4;
      for(const c of arg){view().setUint8(data++,c.charCodeAt(0))}
      view().setUint8(data++,0);
    }
    return 0
  },
  environ_sizes_get(n,s){put(n,0);put(s,0);return 0},
  environ_get(){return 0},
  clock_time_get(id,precision,at){
    view().setBigUint64(at,BigInt(Math.round(performance.now()*1e6)),true);return 0
  },
  fd_write(fd,vec,n,at){
    let size=0;
    for(let i=0;i<n;i++,vec+=8){
      const start=view().getUint32(vec,true), len=view().getUint32(vec+4,true);
      output+=new TextDecoder().decode(new Uint8Array(mem.buffer,start,len));
      size+=len
    }
    put(at,size);return 0
  },
  fd_close(){return 0},fd_seek(){return 8},fd_read(){return 8},
  proc_exit(code){throw code}
};
try {
  const app = new WebAssembly.Instance(mod,{wasi_snapshot_preview1:wasi});
  mem = app.exports.memory;
  app.exports._start()
} catch(e) {
  if(e!==0) output='FAILED '+e+' '+output
}
log.textContent=output||"FAILED no stdout";
document.currentScript.remove()
</script>'''
for variant in sys.argv[2:] or ('simd','swar','matched','hybrid','float','int','uint','v8'):
    for kind,arg in [('fuzz','1000000'),('bench','9')]:
        if kind=='fuzz' and variant in ('float','int','uint','v8','limbs','fused','packed'): continue
        binary = Path(f'build/{kind}-{variant}.wasm').read_bytes()
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'index.html'
            path.write_text(template.replace('ARG',arg).replace('BINARY',base64.b64encode(binary).decode()))
            proc = subprocess.run([chrome,'--headless','--disable-background-networking',
                '--no-first-run','--no-default-browser-check','--disable-extensions',
                '--user-data-dir='+folder+'/profile','--dump-dom',path.as_uri()],
                capture_output=True,text=True,timeout=180,check=True)
            output = re.search('<pre id="log">(.*?)</pre>',proc.stdout,re.S)[1]
        if kind=='fuzz':
            print(variant,output.strip())
            assert '1000000 randomized inputs + edge cases passed' in output and 'FAILED' not in output
        else:
            rows = list(csv.DictReader(io.StringIO(output)))
            assert len(rows)==(864 if variant in ('int','uint','packed') else 2304) and all(float(r['fff'])>0 and float(r['fast_float'])>0 for r in rows),(len(rows),output[-150:], [r for r in rows if r.get("fff")=="0.000000" or r.get("fast_float")=="0.000000"][:1])
            Path(f'build/chrome-{variant}.csv').write_text(output)
