from pathlib import Path
import sys
root=Path(sys.argv[1] if len(sys.argv)>1 else '/usr/share/unicode')
if '15.1.0' not in (root/'DerivedCoreProperties.txt').read_text().splitlines()[0]:
 raise SystemExit('Expected Unicode 15.1.0 data')
flags=[0]*0x110000
excluded=set()
for line in (root/'DerivedCoreProperties.txt').read_text().splitlines():
 row=line.split('#')[0].strip().split(';')
 if len(row)<2 or row[1].strip() not in ('XID_Start','XID_Continue'):continue
 ends=row[0].strip().split('..');a=int(ends[0],16);b=int(ends[-1],16)
 bit=1 if row[1].strip()=='XID_Start' else 2
 for c in range(a,b+1):flags[c]|=bit
for line in (root/'DerivedNormalizationProps.txt').read_text().splitlines():
 row=[x.strip() for x in line.split('#')[0].split(';')]
 if len(row)<2:continue
 ends=row[0].split('..');a=int(ends[0],16);b=int(ends[-1],16)
 if row[1]=='NFC_QC' and row[2]=='N':
  for c in range(a,b+1):flags[c]|=4
 if row[1]=='Full_Composition_Exclusion':excluded.update(range(a,b+1))
pairs=[]
for line in (root/'UnicodeData.txt').read_text().splitlines():
 row=line.split(';');cp=int(row[0],16);flags[cp]|=int(row[3])<<3
 d=row[5].split()
 if len(d)==2 and not d[0].startswith('<') and cp not in excluded:
  a,b=map(lambda x:int(x,16),d)
  pairs.append(a*0x110000+b)
ranges=[];a=0
while a<len(flags):
 b=a+1
 while b<len(flags) and flags[b]==flags[a]:b+=1
 if flags[a]:ranges.append(a+((b-a-1)<<21)+(flags[a]<<42))
 a=b
def encode(value):
    while value >= 128:
        yield (value & 127) | 128
        value >>= 7
    yield value


def write_tables(ranges, pairs):
    codes = sorted({value >> 42 for value in ranges})
    assert len(codes) <= 64
    data = []
    previous = 0
    for value in ranges:
        start = value & 0x1fffff
        data.extend(encode(start - previous))
        data.extend(encode(((value >> 21) & 0x1fffff) << 6 | codes.index(value >> 42)))
        previous = start
    previous = 0
    for pair in pairs:
        data.extend(encode(pair - previous))
        previous = pair

    out = ['/* Generated from Unicode 15.1 UCD. Copyright (c) 2023 Unicode, Inc.',
           ' * Distributed under unicode-LICENSE.txt. */',
           f'#define UNICODE_RANGE_COUNT {len(ranges)}',
           f'#define UNICODE_COMPOSITION_COUNT {len(pairs)}']
    for name, kind, values in [('unicode_flag_codes', 'short', codes),
                               ('unicode_encoded', 'char', data)]:
        out.append(f'static const unsigned {kind} {name}[] = {{')
        for i in range(0, len(values), 20):
            out.append('    ' + ', '.join(map(str, values[i:i+20])) + ',')
        out.append('};')
    Path('src/unicode_data.h').write_text('\n'.join(out) + '\n')


write_tables(ranges, sorted(pairs))
