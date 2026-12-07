"""Convert this target's Boot ELF into 4KiB RAM and eight byte-interleaved lanes."""
import argparse
from pathlib import Path
from elf_contract import Elf

ROOT=Path(__file__).resolve().parent.parent

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--elf',type=Path,default=ROOT/'build/boot/boot_rebuilt.elf')
    ap.add_argument('--out',type=Path,default=ROOT/'build/boot/ram')
    a=ap.parse_args(); elf=Elf(a.elf)
    if elf.h[4]!=0xf9000000 or not elf.loads:
        raise SystemExit('Require Boot entry at 0xF9000000')
    image=bytearray(4096)
    for p in elf.loads:
        offset=p[3]-0xf9000000
        if offset<0 or p[2]!=p[3] or p[4]>p[5] or offset+p[5]>len(image):
            raise SystemExit('Boot LOAD exceeds the 4KiB on-chip RAM')
        image[offset:offset+p[4]]=elf.take(p[1],p[4])
    a.out.mkdir(parents=True,exist_ok=True)
    (a.out/'boot_ram_4096.bin').write_bytes(image)
    for lane in range(8):
        data=image[lane::8]
        (a.out/f'ram_symbol{lane}.hex').write_text(''.join(f'{b:02X}\n' for b in data),encoding='ascii')
        (a.out/f'ram_symbol{lane}.bin').write_text(''.join(f'{b:08b}\n' for b in data),encoding='ascii')
    print('Created 4096-byte RAM and eight 512-byte lanes; .hex for BRAM Editor, .bin for $readmemb')

if __name__=='__main__':main()
