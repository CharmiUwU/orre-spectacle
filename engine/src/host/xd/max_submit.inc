static uint16_t um16(const uint8_t *p,size_t i) {
    return (uint16_t)((p[i]<<8)|p[i+1]);
}
static uint32_t um32(const uint8_t *p,size_t i) {
    return (uint32_t)um16(p,i)<<16|um16(p,i+2);
}
static float umf(const uint8_t *p,size_t i) {
    uint32_t word=um32(p,i);float v; memcpy(&v,&word,4);return v;
}
static GLuint um_vao,um_vbo;
static void um_submit(const UmVertex *stream,int count){
    if(!um_vao){
        glGenVertexArrays(1,&um_vao);glBindVertexArray(um_vao);
        glGenBuffers(1,&um_vbo);glBindBuffer(GL_ARRAY_BUFFER,um_vbo);
        for(unsigned i=0;i<5;i++){
            uintptr_t offset=sizeof(float)*(i<2?4*i:8+2*(i-2));
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i,i<2?4:2,GL_FLOAT,GL_FALSE,sizeof(UmVertex),(const void*)offset);
        }
    }
    glBindVertexArray(um_vao);glBindBuffer(GL_ARRAY_BUFFER,um_vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(sizeof(UmVertex)*count),stream,GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES,0,count);
}
