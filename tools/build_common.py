"""Build the packaged sources with the original per-file compiler options."""
import argparse, json, os, shutil, subprocess, hashlib
from pathlib import Path

PROJECT=Path(__file__).resolve().parent.parent

def compiler(value):
    if value or os.environ.get('RISCV_GCC'):
        p=Path(value or os.environ['RISCV_GCC']).expanduser()
        if p.is_file():return str(p.resolve())
        raise SystemExit('RISCV_GCC / --gcc must name an existing GCC executable')
    ide=os.environ.get('RISCV_IDE_HOME')
    if ide:
        for n in ('riscv-none-elf-gcc.exe','riscv-none-elf-gcc'):
            p=Path(ide)/'toolchain/bin'/n
            if p.is_file():return str(p.resolve())
    found=shutil.which('riscv-none-elf-gcc')
    if found:return found
    raise SystemExit('Set RISCV_GCC to gcc.exe, RISCV_IDE_HOME to the IDE folder, or add the toolchain to PATH')

def build(stage):
    ap=argparse.ArgumentParser()
    ap.add_argument('--gcc',help='Full RISC-V GCC path; original build used GCC 13.4.0')
    ap.add_argument('--out',type=Path,default=PROJECT/'build'/stage)
    args=ap.parse_args()
    cc=compiler(args.gcc); out=args.out.resolve(); source=PROJECT/'software'
    for p in (out,out/'app',out/'boot'):p.mkdir(parents=True,exist_ok=True)
    recipe=PROJECT/('software/BUILD_COMMANDS.json' if stage=='application' else 'boot/BUILD_COMMANDS.json')
    data=json.loads(recipe.read_text('utf-8'))
    mapping={'${ROOT}':source.as_posix(),'${BOOT}':(PROJECT/'boot').as_posix(),'${OUT}':out.as_posix(),'${CC}':cc}
    def expand(v):
        for a,b in mapping.items():v=v.replace(a,b)
        return v.replace(source.as_posix()+'/', './')
    version=subprocess.check_output([cc,'--version'],text=True).splitlines()[0]
    print(version,flush=True)
    results=[]
    for i,c in enumerate(data['commands']):
        log=out/(c['name']+'.log')
        with log.open('wb') as stream:
            r=subprocess.run([expand(x) for x in c['argv']],cwd=source,stdout=stream,stderr=subprocess.STDOUT)
        results.append({'name':c['name'],'returncode':r.returncode})
        if i%16==0 or i+1==len(data['commands']):print(f"[{i+1}/{len(data['commands'])}] {c['name']}",flush=True)
        if r.returncode:
            print(log.read_text('utf-8',errors='replace')[-8000:])
            raise SystemExit(r.returncode)
    outputs=[{'path':p.name,'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in out.glob('*.elf')]
    (out/'BUILD_RESULT.json').write_text(json.dumps({'compiler':version,'results':results,'outputs':outputs},indent=2),encoding='utf-8')
    print(json.dumps(outputs,indent=2))
