"""Second step: pack.py IN.wad OUT.wad"""
import struct,sys
# Write identical lumps once (squashware shares them; the converter undoes that).
d=open(sys.argv[1],'rb').read(); n,o=struct.unpack_from('<ii',d,4)
L=[struct.unpack_from('<ii8s',d,o+16*i) for i in range(n)]
d=bytearray(d); fixed=0
# Some outer walls are marked two-sided but have no other side. The engine would read
# the sector behind them, so clear the mark. (56 byte lines: sides at 28, flags at 48.)
for p,s,m in L:
    if m==b'LINEDEFS':
        assert s%56==0
        for q in range(p,p+s,56):
            f=struct.unpack_from('<H',d,q+48)[0]
            if f&4 and struct.unpack_from('<H',d,q+30)[0]==0xffff: struct.pack_into('<H',d,q+48,f&~4); fixed+=1
d=bytes(d); print('lines fixed',fixed)
out=bytearray(12); at={}; rows=[]; big=sorted({d[p:p+s] for p,s,_ in L if s},key=lambda b:(-len(b),b))
place={}
for b in big:
    k=out.find(b) if len(b)<4000 else -1
    while k>=0 and k%4: k=out.find(b,k+1)
    if k<0:
        while len(out)%4: out.append(0)
        k=len(out); out+=b
    place[b]=k
while len(out)%4: out.append(0)
t=len(out)
for p,s,m in L: out+=struct.pack('<ii8s',place.get(d[p:p+s],0) if s else 0,s,m)
struct.pack_into('<4sii',out,0,b'IWAD',n,t); open(sys.argv[2],'wb').write(out); print(sys.argv[2],n,'lumps',len(out))
