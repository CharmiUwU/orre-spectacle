"""The compiled inner loop (raster.c): made once into the stage's private folder, then loaded by every process."""
import ctypes
import os
from pathlib import Path
import subprocess
import sys

import numpy as np

F32, I32, U8 = ctypes.c_float, ctypes.c_int, ctypes.c_uint8
_library = None


def prepare(folder):
    """compile raster.c into the folder, unless it is there"""
    target = Path(folder) / ('raster.dylib' if sys.platform == 'darwin' else 'raster.so')
    if not target.is_file():
        target.parent.mkdir(parents=True, exist_ok=True)
        new = target.with_suffix('.new')
        subprocess.run(['cc', '-O2', '-shared', '-fPIC', '-o', new, Path(__file__).with_name('raster.c'), '-lm'], check=True)
        os.replace(new, target)
    return target


def load(path):
    global _library
    _library = ctypes.CDLL(str(path))


def pointer(array, kind):
    return array.ctypes.data_as(ctypes.POINTER(kind))


def draw(picture, depth, ids, part, triangles, xyz, normals, visible, light, uv=None, image=None, wrap=(0, 0), colour=(1, 1, 1), alpha=1.0, mode=0,
         cull=0, image_alpha=0, lit=0):
    """triangles onto a picture (height, width, 4) with its depth; uv, xyz, normals and light are 32-bit floats"""
    h, w = depth.shape
    triangles = np.ascontiguousarray(triangles, np.int32)
    colour = np.array(colour, np.float32)
    _library.draw(w, h, pointer(picture, F32), pointer(depth, F32), pointer(ids, I32) if ids is not None else None, part, len(triangles),
                  pointer(triangles, I32), pointer(xyz, F32), pointer(uv, F32) if uv is not None else None, pointer(normals, F32), pointer(visible, U8),
                  pointer(image, U8) if image is not None else None, *((image.shape[1], image.shape[0]) if image is not None else (0, 0)), *wrap,
                  pointer(colour, F32), F32(alpha), mode, cull, image_alpha, lit, pointer(light, F32))
