from check import *
def objects(p,keys):
 d=p.d;m=get(d,44,'I')[0];nm,mo,nk,ko=get(d,m+8,'IIII')
 for idx in range(nk):
  i=m+ko+idx*64;k=name(d,i,32)
  if k not in keys:continue
  ns,so=get(d,i+32,'II')
  for j in range(ns):
   group,mdl,a,b,sz,ne,eo=get(d,m+so+j*24,'hhhhBxHI')
   label=name(d,m+mo+80*mdl,32) if mdl>=0 else ''
   yield k,group,label,a,b,sz,[m+eo+l*32 for l in range(ne)]
if __name__=='__main__':
 p=Pack()
 for k,g,n,a,b,s,evt in objects(p,sys.argv[1:]):
  print(k,g,n,a,b,s,len(evt))
  for o in evt:
   aa,bb,c,sz,e,mode,mask,i,j,*v=get(p.d,o,'hhH6B5f')
   if c in (124,125,128,129,132):print(' ',aa,bb,c,sz,mode,i,j,np.round(v[:3],2))
