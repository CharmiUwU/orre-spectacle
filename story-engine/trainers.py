"""Build local skinning profiles for the two story games from the owner's discs."""
import math
from pathlib import Path
import re
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent/'tools'), str(HERE.parent/'builders/z-body')]
from gcdisc import Disc, Fsys
from hsd_read import Reader, align32
from model import mat_inv, mat_mul, mat_srt

MAX_JOINTS = 160
# A second complete body shares the scene hierarchy in this archive.
SECOND = (93, 96, 109, 101, 102, 104, 120, 121, 123, 137, 138, 140, 131, 132, 134)


def landmarks():
    result = {}
    for line in (HERE/'landmarks.txt').read_text().splitlines():
        if not line or line.startswith('#'):
            continue
        names, *parts = line.split('|')
        roles = tuple(int(n) for part in parts for n in part.split())
        for name in names.split():
            if name in result or len(roles) != 15:
                raise ValueError('Invalid landmark list for '+name)
            result[name] = roles
    return result


def read_model(data):
    def word(offset):
        return struct.unpack_from('>I', data, offset)[0]
    start = 0x40
    if data[0x1a:0x1c] == b'\0\x0c' and word(16) <= 64:
        start = align32(0x84 + word(16)*0xd0) + align32(word(8))
    return Reader(data[start:start+word(0)]).read(False)


def profile(name, model, roles):
    joints = model.joints
    if not 1 <= len(joints) <= MAX_JOINTS:
        raise ValueError('Unsupported trainer hierarchy size for '+name)
    # Unweighted sockets have only a local transform. Derive their neutral
    # matrices from the nearest weighted ancestor, never from an idle frame.
    rest = []
    for i, joint in enumerate(joints):
        if not -1 <= joint.parent < i:
            raise ValueError('Bad parent in '+name)
        if joint.inv_bind:
            m = mat_inv(joint.inv_bind)
        else:
            m = model.local(i)
            if joint.parent >= 0:
                m = mat_mul(rest[joint.parent], m)
        if not all(math.isfinite(n) for n in m):
            raise ValueError('Invalid bind matrix in '+name)
        rest.append(m)

    def ancestors(i):
        while i >= 0:
            yield i
            i = joints[i].parent

    bodies = [roles] + ([SECOND] if name == 'klein_2101' else [])
    drives = {}
    scales = []
    for b, body in enumerate(bodies):
        waist, chest, head = body[:3]
        used = [i for i in body if i]
        if (len(set(used)) != len(used) or any(i < 1 or i >= len(joints) or
                not joints[i].inv_bind for i in used) or waist not in ancestors(chest)
                or chest not in ancestors(head)):
            raise ValueError('Invalid torso in '+name)
        for r in (3, 6, 9, 12):
            a, m, end = body[r:r+3]
            if not a and r >= 9 and not (m or end):
                continue
            if (not a or not m or not end or joints[m].parent != a or joints[end].parent != m
                    or (r < 9 and chest not in ancestors(a))):
                raise ValueError('Invalid limb in '+name)
            for x, y in ((a, m), (m, end)):
                if math.dist(rest[x][3::4], rest[y][3::4]) < .01:
                    raise ValueError('Degenerate limb in '+name)
        for role, node in enumerate(body):
            if node:
                drives[node] = 15*b + role
        # Preserve the proportions of each model and compose in the
        # choreographed shot's units. Weight shoulder height over headwear.
        height = (rest[body[3]][7]+rest[body[6]][7])*.5
        scales.append(1/(.68*height/12.64 + .32*rest[head][7]/14.37))
        if b:
            drives[83] = 15
        # Shoulder sockets sit above the upper arm. Hair, fingers, clothing,
        # props and other descendants inherit their nearest mapped parent.
        for r in (3, 6):
            arm = body[r]
            for i in ancestors(joints[arm].parent):
                if i == chest:
                    break
                if math.dist(rest[arm][3::4], rest[i][3::4]) * scales[-1] < .25:
                    drives[i] = 15*b + r
        if chest != joints[head].parent:
            drives[joints[head].parent] = 15*b+1
    if name == 'mcgroudon_1101':
        # Fold the parked machine's claws down from their bind pose.
        for pivot, side in ((14, -1), (23, 1)):
            x, y, z = rest[pivot][3::4]
            local = mat_srt((1, 1, 1), (0, 0, 0), (-x, -y, -z))
            swing = mat_srt((1, 1, 1), (0, -.32*side, -.99*side), (x, y, z))
            for i in range(len(joints)):
                if pivot in ancestors(i):
                    rest[i] = mat_mul(swing, mat_mul(local, rest[i]))
    drivers = []
    for i, joint in enumerate(joints):
        drivers.append(drives.get(i, drivers[joint.parent] if joint.parent >= 0 else 0))
    # Loose handheld props have their own skin and a separate idle track.
    # Both hands are occupied during these shots. Stow only that mesh and
    # restore its original visibility after each render pass.
    loose = {'jiji_a_a1': 39, 'baba_a_a1': 3 if len(joints) == 28 else 7,
             'geinin_a1': 45, 'bigboss_0101': 9}.get(name)
    if loose is not None and joints[loose].inv_bind:
        raise ValueError('Expected an independent prop for '+name)
    framing = {
        'klein_2101': 1.24, 'mcgroudon_1101': 1.10,
        'bigboss_0101': 1.24, 'bigboss_1101': 1.28,
        'sityo_a1': 1.16, 'boss555_a1': 1.24, 'mirrabo_0101': 1.24,
        'sailor2_0101': 1.15, 'sailor2_1101': 1.15,
        'battleyama_a1': 1.15, 'boss999_a1': 1.15,
    }.get(name, 1.065)
    return rest, drivers, bodies, scales, loose, framing


def array(values):
    return '{' + ','.join(str(n) for n in values) + '}'


def floats(values):
    return array(format(n if abs(n) >= 1e-37 else 0., '.9e')+'f' for n in values)


def build_profiles(iso, game, output):
    table = landmarks()
    disc = Disc(iso)
    models = {}
    try:
        for filename in sorted(disc.files):
            match = re.fullmatch(r'pkx_(.*_(?:[ab]\d+|\d{4}))\.fsys', filename)
            if not match:
                continue
            name = match[1]
            key = 'baba_colosseum' if name == 'baba_a_a1' and game == 'colosseum' else name
            fs = Fsys(disc.read(filename))
            model = read_model(fs.extract(fs.entries[0]))
            models[name] = model, profile(name, model, table[key])
    finally:
        disc.f.close()
    if len(models) != {'colosseum': 74, 'xd': 140}[game]:
        raise ValueError('Incomplete trainer inventory for '+game)
    model, (_, _, bodies, _, _, _) = models['ken_a1']
    lines = ['/* Generated locally from the selected game. */',
             'static const unsigned char tr_source[] = '+array(bodies[0])+';',
             'static const float tr_inverse[][12] = {']
    for i in bodies[0]:
        lines.append(floats(model.joints[i].inv_bind)+',')
    lines += ['};', 'static const TrProfile tr_profiles[] = {']
    for name, (model, (rest, drivers, bodies, scales, loose, framing)) in models.items():
        lines.append('{"%s",%d,%d,%.5ff,%s,{%s},{' % (name, len(rest), len(bodies), framing,
                     floats(scales), ','.join(array(ids) for ids in bodies)))
        for i, (j, m, r) in enumerate(zip(model.joints, rest, drivers)):
            stamp = j.inv_bind[3::4] if j.inv_bind else (0, 0, 0)
            # The mechanical opponent contains its own pilot. Use that body's
            # hands for the ball and leave the chassis intact behind the pilot.
            pilot = name == 'mcgroudon_1101'
            visibility = -1 if pilot and i == 78 else int(i == loose)
            if pilot and i < 77:
                r = -1
            lines.append('{%d,%d,%d,%s,%s},' %
                         (j.parent, r, visibility, floats(stamp), floats(m)))
        lines.append('}},')
    lines.append('};')
    output.write_text('\n'.join(lines)+'\n')
    print(f'{game}: checked {len(models)} trainer models, '
          f'{sum(len(m.joints) for m, _ in models.values())} joints', flush=True)


def replace(text, old, new):
    if text.count(old) != 1:
        raise ValueError('Unexpected trainer player code near '+old[:50])
    return text.replace(old, new)


def install(repo, game, iso):
    host = repo/'host'
    build_profiles(iso, game, host/'story_profiles.h')
    (host/'story_pose.inc').write_text((HERE/'trainer.inc').read_text())

    path = host/'xd_throw.inc'
    code = path.read_text()
    code = replace(code, 'static int xdmax_bind(gptr model,int f,f32 height) {',
                   '''static int xdmax_relight(int);
extern void __real_HSD_JObjDispAll(void*,void*,u32,u32);
#include "story_pose.inc"
static int xdmax_bind(gptr model,int f,f32 height) {''')
    code = replace(code, 'if(root!=xdm.root || f<xdm.frame) {',
                   '''if(root!=xdm.root || !f || f<xdm.frame) {
        tr_max.profile=NULL;''')
    code = replace(code, '        colo_log("[XD Max] Live trainer',
                   '''        if(!xdm.rig && xdm.rigs[1].n==63 && tr_bind(&tr_max,root))
            xdm.rig=&xdm.rigs[1];
        colo_log("[XD Max] Live trainer''')
    code = replace(code, "neither Michael's 85 nor Wes's 63 hierarchy", 'unrecognized trainer model')
    code = replace(code, "        // Give both of XD's silhouettes",
                   '''        if(tr_max.profile) *fov=tr_lens(*fov,tr_max.profile);
        // Give both of XD's silhouettes''')
    code = replace(code, '    for(u32 i=0;i<clip->n;i++) {\n        const float* v=keys+12*i;',
                   '''    if (tr_max.profile) {
        float adjusted[63*12];
        if (grip) {
            memcpy(adjusted,keys,sizeof adjusted);
            xdmax_grip(keys+12*wrist,keys+12*wrist,grip,adjusted+12*wrist);
            keys=adjusted;
        }
        tr_draw(&tr_max,keys,xdm.axes,xdm.org,1.f,jobj,view,flags,mode);
        return;
    }
    for(u32 i=0;i<clip->n;i++) {
        const float* v=keys+12*i;''')
    path.write_text(code)

    path = host/'xd_zdance.inc'
    code = path.read_text()
    code = replace(code, '    if(!zd.rig){', '''    tr_z.profile=NULL;
    if(!zd.rig && tr_bind(&tr_z,zd.root)){
        rig=1;
        zd.rig=&zdl.rig[rig];
    }
    if(!zd.rig){''')
    code = replace(code, '    const f32 sign=zd.forward[0],side=zd.forward[2];',
                   '''    const f32 sign=zd.forward[0],side=zd.forward[2];
    if(tr_z.profile) {
        const float axes[3][3]={{side,0,sign},{0,1,0},{-sign,0,side}};
        const f32 before=xdm.axes[0][2];
        xdm.axes[0][2]=sign;
        tr_draw(&tr_z,pose,axes,zd.origin,unit,obj,view,flags,mode);
        xdm.axes[0][2]=before;
        zd.draws++;
        return 1;
    }''')
    code = replace(code, '        if(zd.rig->joints==85)fov+=2.f;',
                   """        if(zd.rig->joints==85)fov+=2.f;
        if(tr_z.profile){
            fov=tr_lens(fov,tr_z.profile);
            if(tr_z.profile->joint[0].driver<0){
                /* The pilot has a seated lower body. Keep the camera on
                 * the visible costume when cutting to the wide shot. */
                float dx=eye[0]-at[0],dz=eye[2]-at[2];
                float span=sqrtf(dx*dx+dz*dz)*tanf(.008726646f*fov);
                if(span>6.8f){
                    fov=114.591559f*atanf(tanf(.008726646f*fov)*6.8f/span);
                    float lift=fmaxf(0.f,11.5f+zd.origin[1]-at[1]);
                    at[1]+=lift;
                    eye[1]+=lift;
                }
            }
        }""")
    code = replace(code, '        zdance_world(wrist,zd.origin,local,1.f);',
                   """        if(tr_z.profile){
            TrDrive d[TR_ROLES];
            tr_fit(tr_z.profile,0,pose,d);
            const int hand=zd.rig->wrist==29?5:8;
            TrVec ring=tr_plus(tr_mul(d[hand].pivot,.87f),tr_mul(d[hand-1].pivot,.13f));
            local[0]=ring.x; local[1]=ring.y; local[2]=ring.z;
        }
        zdance_world(wrist,zd.origin,local,1.f);""")
    code = replace(code, '        v[0]=head[3];',
                   """        float anchor[12];
        if(tr_z.profile)head=tr_head(tr_z.profile,pose,anchor);
        v[0]=head[3];""")
    code = replace(code, '        const u8 *path=zfx.path+32*206;',
                   """        float anchor[12];
        if(tr_z.profile)head=tr_head(tr_z.profile,zdl.matrices+12*zd.rig->joints*zd.tick,anchor);
        const u8 *path=zfx.path+32*206;""")
    code = replace(code, 'rig?"Wes":"Michael",zd.rig->joints',
                   'tr_z.profile?tr_z.profile->name:(rig?"Wes":"Michael"),'
                   'tr_z.profile?(u32)tr_z.profile->count:zd.rig->joints')
    path.write_text(code)
