/* Optional local test. Dump HSD world joint matrices and parent indices for retargeting. */
static void mx_probe_node(FILE *fp,gptr j,int par,int *n){
    while(j && *n<384){
        int index=(*n)++;
        fprintf(fp,"%d %d %08x %08x",index,par,j,rd32(j+0x14));
        for(int i=0;i<12;i++)fprintf(fp," %.7g",rdf32(j+0x44+4*i));
        fprintf(fp,"\n");
        mx_probe_node(fp,rd32(j+0x10),index,n);
        j=rd32(j+8);
    }
}
static void mx_probe(gptr model,int f,int slot,const f32* origin,const f32* front){
    const char* dir=getenv("XD_THROW_PROBE");
    if(!dir || !model || (f>1 && f%20!=0) || f>460)return;
    char path[2048]; snprintf(path,sizeof path,"%s/pose-%d-%03d.txt",dir,slot,f);
    FILE* fp=fopen(path,"w"); if(!fp)return;
    colo_model_joint_span(G(model),1);
    fprintf(fp,"# %.6f %.6f %.6f %.6f %.6f %.6f\n",origin[0],origin[1],origin[2],front[0],front[1],front[2]);
    int n=0;
    mx_probe_node(fp,rd32(model+((rd32(model)&0x80)?0x14:0x0c)),-1,&n);
    fclose(fp);
}
