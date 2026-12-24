from pathlib import Path
import hashlib,struct,gzip,json
m=Path("Manager")
dll=Path("ViceWave.dll").read_bytes()
def digest(b):return hashlib.sha256(b).hexdigest().upper()
rows=[]
with (m/"Content.bin").open("rb") as src,(m/"Content.new").open("wb") as dst:
 for line in (m/"Index.txt").read_text().splitlines():
  typ,name,h,prev,off,n=line.split("|")
  start=dst.tell()
  src.seek(int(off))
  file=Path("overlay")/Path(name).name
  if name=="mods/ViceWave.dll":data=dll
  elif name=="plugins/ViceWave/program.json":data=json.dumps(dict(version="3.2.3",game="1.0.2.1",format="native",sha256=digest(dll))).encode()
  elif name=="plugins/ViceWave/Overlay68/"+file.name and file.is_file():data=file.read_bytes()
  else:
   size=0
   while size<int(n):
    head=src.read(4);z=src.read(struct.unpack("<i",head)[0]);size+=len(gzip.decompress(z));dst.write(head+z)
   rows.append("|".join([typ,name,h,prev,str(start),n]));continue
  for i in range(0,len(data),1048576):
   z=gzip.compress(data[i:i+1048576],compresslevel=6,mtime=0)
   dst.write(struct.pack("<i",len(z))+z)
  rows.append("|".join([typ,name,digest(data),prev,str(start),str(len(data))]))
(m/"Content.new").replace(m/"Content.bin")
(m/"Index.txt").write_text(chr(10).join(rows)+chr(10),"utf8",newline=chr(10))
