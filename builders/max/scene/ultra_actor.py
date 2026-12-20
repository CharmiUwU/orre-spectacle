"""Compact vertex stream for the activation prop."""
import struct
import numpy as np
FILE = struct.Struct('<4s7I')  # RACT version rigCount fps G-Max national number Sword battle cm reserved[2]
RIG = struct.Struct('<5I7f4I')  # totalFrames vertices indices parts textures unit lo[3] hi[3] bytes oneShot resume transition
PART = struct.Struct('<4I')   # firstIndex indexCount textureNumber alphaCut | surface flags
TEX = struct.Struct('<4I')    # width height wrapS wrapT (0 clamp, 1 repeat, 2 mirror)
STATIC = np.dtype([('uv','<f4',2),('rgba','u1',4)])

def _pack_poses(poses, unit):
    """Quantize centered geometry. A transition uses the original rig's unit."""
    position = poses[:,:,:3]
    normal = poses[:,:,3:]
    normal /= np.maximum(1e-12,np.linalg.norm(normal,axis=2,keepdims=True))
    position /= unit
    normal *= 32767
    if not np.isfinite(poses).all() or np.abs(position).max()>32767:
        raise ValueError('Pose exceeds the signed actor coordinate range')
    return np.rint(poses).astype('<i2')
