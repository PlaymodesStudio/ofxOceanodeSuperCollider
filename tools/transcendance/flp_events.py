import struct,pathlib

def events(path):
 b=pathlib.Path(path).read_bytes();i=b.index(b'FLdt')+8
 while i<len(b):
  id=b[i];i+=1
  if id<192:n=1 if id<64 else 2 if id<128 else 4
  else:
   n=0;s=0
   while True:
    v=b[i];i+=1;n|=(v&127)<<s;s+=7
    if not v&128:break
  yield id,b[i:i+n];i+=n
if __name__=='__main__':
 for var in ['original','priority']:
  print(var)
  for id,b in events('/tmp/transcendance/'+var+'/TRANCE ZEN DANCE11.flp'):
   if id==65:print('pat',struct.unpack('<H',b)[0])
   if id==224:print('notes',len(b),b[:64].hex(' '))
   if id==233:print('playlist',len(b),b[:160].hex(' '))
