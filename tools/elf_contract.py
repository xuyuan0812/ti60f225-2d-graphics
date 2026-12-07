"""Bounded ELF32 RISC-V reader for this project's offline image preparation."""
import hashlib, struct
from pathlib import Path

def need(ok,message):
    if not ok: raise ValueError(message)
def sha(data):return hashlib.sha256(data).hexdigest()
class Elf:
    def __init__(self,path):
        self.path=Path(path)
        need(self.path.is_file() and not self.path.is_symlink(),'ELF must be a regular non-symlink file')
        need(52<=self.path.stat().st_size<=16*1024*1024,'ELF size outside supported bound')
        self.raw=self.path.read_bytes();self.digest=sha(self.raw)
        self.h=struct.unpack('<16sHHIIIIIHHHHHH',self.take(0,52));h=self.h
        need(h[0][:7]==b'\x7fELF\x01\x01\x01' and h[1:4]==(2,243,1),'Require ELF32 little-endian executable RISC-V')
        need(h[7] in (0,1,4,5) and h[8]==52 and h[9]==32 and 0<h[10]<=128,'Require RV32 IM/soft or IMFD/double ABI with optional RVC and bounded program headers')
        self.ph=[struct.unpack('<8I',self.take(h[5]+i*32,32)) for i in range(h[10])]
        self.loads=[p for p in self.ph if p[0]==1]
        need(h[11]==40 and 0<h[12]<=256 and h[13]<h[12],'Require bounded section table')
        self.sections=[struct.unpack('<10I',self.take(h[6]+i*40,40)) for i in range(h[12])]
        sh=self.sections[h[13]];names=self.take(sh[4],sh[5])
        self.named={}
        for s in self.sections:
            n=self.string(names,s[0]);need(n not in self.named,'Duplicate section name');self.named[n]=s
        self.symbols={}
        for s in self.sections:
            if s[1]!=2:continue
            need(s[9]==16 and s[5]%16==0 and s[6]<len(self.sections),'Invalid symbol table')
            st=self.sections[s[6]];need(st[1]==3,'Invalid symbol strings');strings=self.take(st[4],st[5])
            for off in range(s[4],s[4]+s[5],16):
                n,v,size,info,other,index=struct.unpack('<IIIBBH',self.take(off,16))
                if index:
                    name=self.string(strings,n)
                    self.symbols.setdefault(name,[]).append({'value':v,'size':size,'section':index})
    def take(self,off,n):
        need(0<=off<=len(self.raw) and 0<=n<=len(self.raw)-off,'ELF range outside file')
        return self.raw[off:off+n]
    @staticmethod
    def string(data,off):
        need(0<=off<len(data),'String index outside table');end=data.find(b'\0',off);need(end>=off,'Unterminated string')
        return data[off:end].decode('ascii')
    def sym(self,name):
        rows=self.symbols.get(name,[]);need(len(rows)==1,'Missing/ambiguous contract symbol '+name);return rows[0]
    def value(self,name):return self.sym(name)['value']
    def section(self,name):
        need(name in self.named,'Missing section '+name);return self.named[name]
    def unchanged(self):need(sha(self.path.read_bytes())==self.digest,'ELF changed during conversion')
