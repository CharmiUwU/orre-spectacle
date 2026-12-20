"""Refine selected emitters after texture resolution and thinning."""
KEYS={'move-'+str(k)for k in (444,585,620,616,450,508,402,694,390,482,661,662,614,520,799)}
def stage(key,path,edits):
    import moon,rock,late,flight,curtain
    change={"move-585":moon.change,"move-444":rock.change,"move-620":flight.change}.get(key,late.change)
    import rec,struct
    b=bytearray(path.read_bytes())
    ns,so,nr,ro=struct.unpack_from('>4I',b,8)
    if key=='move-585':
        # The GX shaft uses the glow texture placed by ew585_bullet.
        nt,to=struct.unpack_from('>II',b,24)
        assert nt>4 and struct.unpack_from('>I',b,to+4*32+16)[0]==0x315a9acf
    for i in range(ns):
        name,first,count=struct.unpack_from('>48sHH',b,so+64*i)
        pk=name.split(b'\0')[0].decode()
        for j in range(first,first+count):
            o=ro+j*rec.REC_SIZE
            r=rec.unpack(b[o:o+rec.REC_SIZE])
            change(pk,r['name'],r,edits)
            if key=='move-694':curtain.change(pk,r['name'],r,edits)
            b[o:o+rec.REC_SIZE]=rec.pack(r)
    if key=='move-694':curtain.mesh(b,0)
    path.write_bytes(b)
