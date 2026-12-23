import struct, collections
class ELF:
 def __init__(self,path):
  b=path.read_bytes();self.b=b;assert b[:6]==b'\x7fELF\x01\x01';h=struct.unpack_from('<16sHHIIIIIHHHHHH',b);off,ent,num,si=h[6],h[11],h[12],h[13];self.sh=[struct.unpack_from('<10I',b,off+i*ent) for i in range(num)];st=self.data(si)
  self.names=[self.string(st,s[0]) for s in self.sh]; sy=self.names.index('.symtab');tab=self.data(sy);strings=self.data(self.sh[sy][6]);self.syms=[]
  for i in range(0,len(tab),16):
   no,val,sz,info,other,idx=struct.unpack_from('<IIIBBH',tab,i);self.syms.append((self.string(strings,no) or (self.names[idx] if idx<len(self.names) and idx else ''),val,sz,info,idx))
  self.rels=collections.defaultdict(list)
  for i,s in enumerate(self.sh):
   if s[1]==9:
    for off in range(0,s[5],8):
     loc,info=struct.unpack_from('<II',self.data(i),off);self.rels[s[7]].append((loc,info&255,self.syms[info>>8]))
 def data(self,i):s=self.sh[i];return self.b[s[4]:s[4]+s[5]]
 @staticmethod
 def string(b,i):return b[i:b.find(b'\0',i)].decode(errors='replace')
def bl(p,t):
 imm=(t-(p+4))&0x1ffffff;s=(imm>>24)&1;i1=(imm>>23)&1;i2=(imm>>22)&1
 return struct.pack('<HH',0xf000|(s<<10)|((imm>>12)&0x3ff),0xd000|((1^(i1^s))<<13)|((1^(i2^s))<<11)|((imm>>1)&0x7ff))
