/* The native Colosseum models draw at a larger scale than their raw joint
 * spans. Frame the final form in world units and keep the camera outside
 * the expanding ball. Keep Wes's own hand, wind-up and throw shots. */
if (x->mode==1) {
    const f32 h=x->m->h*x->m->k;
    if(f>=438 && h>1.f && h<400.f) {
        const f32 open=xdmax_ramp(f,464,684);
        const f32 turn=xdmax_ramp(f,674,1035);
        const f32 side=.20f-.60f*turn;
        const f32 dist=h*(.68f+.73f*open-.21f*turn);
        for(int j=0;j<3;j++) {
            eye[j]=feet[j]+dist*(x->ez[j]+ex[j]*side);
            at[j]=feet[j];
        }
        eye[1]=feet[1]+h*(.045f+.16f*turn);
        at[1]=feet[1]+h*(.19f+.27f*open+.096f*turn);
        fov=48.f+4.f*open-5.f*turn;
    } else if(!trainer_shot && f>=96 && f<438) {
        /* Other trainer classes use their own animation and proportions. */
        const f32 turn=xdmax_ramp(f,96,432);
        for(int j=0;j<3;j++) {
            eye[j]=ot[j]+(20.f+4.f*turn)*x->ez[j]+(10.f-18.f*turn)*ex[j];
            at[j]=ot[j];
        }
        eye[1]=ot[1]+7.f;
        at[1]=ot[1]+10.f;
        fov=46.f;
    }
}
