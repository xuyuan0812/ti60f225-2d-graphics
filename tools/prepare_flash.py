"""Create an 8MiB-bounded GMI1 Flash image from a matching active FPGA image and app."""
import argparse, binascii, hashlib, json, re, struct
from pathlib import Path
from elf_contract import Elf

ROOT=Path(__file__).resolve().parent.parent

def active_configuration(path, pairing, boot):
    lines=path.read_text('ascii').split()
    if not lines or not all(re.fullmatch(r'[0-9A-Fa-f]{2}', x) for x in lines):
        raise SystemExit('Require Efinity one-byte-per-line active HEX')
    cfg=bytes(int(x,16) for x in lines)
    if len(cfg)<256 or len(cfg)>0x380000:
        raise SystemExit('FPGA configuration size exceeds the configuration slot')
    try:
        header=cfg[:256].decode('ascii')
    except UnicodeDecodeError:
        raise SystemExit('Require an Efinity configuration header')
    for key,value in {'Family':'Titanium','Device':'Ti60F225','Width':'1','Mode':'active','4Byte':'0'}.items():
        fields=re.findall(r'^'+key+r':[ \t]*(.*?)\r?$',header,re.MULTILINE)
        if fields!=[value]:
            raise SystemExit(f'FPGA configuration requires {key}: {value}')
    record=json.loads(pairing.read_text('utf-8'))
    if hashlib.sha256(cfg).hexdigest()!=record.get('active_config_decoded_sha256'):
        raise SystemExit('Active configuration SHA256 differs from the Boot pairing record')
    loader=Elf(boot)
    if loader.digest!=record.get('boot_elf_sha256'):
        raise SystemExit('Boot ELF SHA256 differs from the configuration pairing record')
    if loader.h[4]!=0xf9000000 or not loader.loads:
        raise SystemExit('Require Boot entry at 0xF9000000')
    for p in loader.loads:
        if p[2]!=p[3] or p[4]>p[5] or p[3]<0xf9000000 or p[3]+p[5]>0xf9001000:
            raise SystemExit('Boot LOAD exceeds the 4KiB on-chip RAM')
    loader.unchanged()
    return cfg

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--app',type=Path,default=ROOT/'firmware/application.elf')
    ap.add_argument('--fpga',type=Path,default=ROOT/'firmware/flash/fpga_active.hex')
    ap.add_argument('--boot',type=Path,default=ROOT/'firmware/flash/boot_flash8m.elf')
    ap.add_argument('--pairing',type=Path,default=ROOT/'firmware/flash/FLASH_LAYOUT.json',
                    help='JSON binding active_config_decoded_sha256 to boot_elf_sha256')
    ap.add_argument('--out',type=Path,default=ROOT/'build/flash')
    a=ap.parse_args()
    cfg=active_configuration(a.fpga,a.pairing,a.boot)
    elf=Elf(a.app)
    if len(elf.loads)!=1:raise SystemExit('Require the current single LOAD application layout')
    p=elf.loads[0]
    if elf.h[4]!=0x1000 or p[2]!=0x1000 or p[3]!=0x1000 or not (0<p[4]<=p[5]<=0x3ef000) or p[4]%4:
        raise SystemExit('Application LOAD/entry violates the current Boot contract')
    payload=elf.take(p[1],p[4])
    words=[0x31494d47,1,64,len(payload),0x1000,0x1000,0,binascii.crc32(payload),0]+[0]*7
    header=struct.pack('<16I',*words);words[8]=binascii.crc32(header);header=struct.pack('<16I',*words)
    image=cfg+b'\xff'*(0x380000-len(cfg))+header+payload
    if len(image)>0x800000:raise SystemExit('Image exceeds the 8MiB Flash capacity')
    elf.unchanged()
    a.out.mkdir(parents=True,exist_ok=True)
    (a.out/'flash_image.bin').write_bytes(image)
    with (a.out/'flash_image.hex').open('wb') as stream:
        for offset in range(0,len(image),65536):
            text=image[offset:offset+65536].hex('\n').upper().replace('\n','\r\n')+'\r\n'
            stream.write(text.encode('ascii'))
    (a.out/'application_gmi1.bin').write_bytes(header+payload)
    print(json.dumps({'span_bytes':len(image),'capacity_bytes':0x800000,'tail_free_bytes':0x800000-len(image),'payload_bytes':len(payload),'checks':['active SPI x1, 24-bit address','Ti60F225','configuration/Boot SHA256 pairing','application LOAD layout','8MiB capacity']},indent=2))

if __name__=='__main__':main()
