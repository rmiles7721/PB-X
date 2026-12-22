import struct
HDR=815
def read(path):
    d=open(path,'rb').read(); h=d[:HDR]; p=HDR; out=[]
    while p+8<=len(d):
        ln,nh,c,hi,pc,fl=struct.unpack_from('<HHBBBB',d,p); p+=8
        s=d[p:p+ln]; p+=ln; k=d[p:p+nh]; p+=nh
        out.append(dict(text=s,hot=k,color=c,hi=hi,pc=pc,flags=fl))
    return h,out
def write(path,h,prs):
    b=bytearray(h)
    for r in prs:
        b+=struct.pack('<HHBBBB',len(r['text']),len(r['hot']),r['color'],r['hi'],r['pc'],r['flags'])+r['text']+r['hot']
    open(path,'wb').write(b)
