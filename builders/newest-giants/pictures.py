"""Which pictures of a giant are made again from Sword's, and which of them twice as fine."""
import numpy as np

import colours
import finer
import flames
import places
import replace
from paint import Painting

FINE = 1.9                             # (a picture is made twice as fine where the entrance shows a texel this many points wide)
TALL = 1584                            # (points: how high the body stands at the entrance)
STRAY = .002                           # (share of texels that may look otherwise when doubled)


def _area(points):
    return np.linalg.norm(np.cross(points[:, 1] - points[:, 0], points[:, 2] - points[:, 0]), axis=1).sum()


def _height(giant):
    """the height of the body in the idle, without the cloud and the parts it does not show"""
    points, _normals, there = giant.look.skin(giant.look.idle, 0)
    seen = np.zeros(len(points), bool)
    for part in giant.pairs:
        if not part.hidden and giant.model.materials[part.mesh.material].alpha > .02:
            seen[part.span[0]:part.span[1]] = True
    return float(np.ptp(points[seen & there][:, 1]))


def _texel(giant, picture, height):
    """the points on the screen that the entrance gives a texel, on the part where it is widest"""
    image, widest = giant.model.images[picture], 0.0
    for part in giant.shown(giant.readers(picture)):
        u = giant.corners(part) * [image.width, image.height]
        used = np.abs((u[:, 1, 0] - u[:, 0, 0]) * (u[:, 2, 1] - u[:, 0, 1]) - (u[:, 2, 0] - u[:, 0, 0]) * (u[:, 1, 1] - u[:, 0, 1])).sum()
        widest = max(widest, TALL / height / max((used / max(_area(giant.points[part.triangles]), 1e-9)) ** .5, 1e-6))
    return widest


def _against_sword(giant, picture, parts):
    """how fine a picture is against the finest of Sword's own pictures there, across and down (1: texel for texel)"""
    image, sizes = giant.model.images[picture], []
    for n, own in parts.items():
        look, (fit, _miss) = giant.source.info.look(n), giant.fit(own[0])
        layers = ('Col0Tex', look['C']), ('LyCol0Tex', look['L']), ('EmissionMaskTex', look['L' if look['euv'] else 'C'])
        found = [(giant.source.plain.rgba(n, which), place) for which, place in layers]
        found = [(abs(fit[0] * place[0]) * a.shape[1], abs(fit[2] * place[1]) * a.shape[0]) for a, place in found if a is not None]
        if found:
            sizes.append(np.max(found, 0))
    return np.min([image.width, image.height] / np.array(sizes), 0) if sizes else (1.0, 1.0)


def _contours(giant, picture, materials):
    """whether Sword's picture has contours there worth more texels: at least one seen texel in two hundred where two
    neighbours differ by more than a tenth"""
    image, source = giant.model.images[picture], giant.source
    w, h, sharp, every = image.width, image.height, 0.0, 0.0
    for n in materials:
        for box, area in places.boxes(giant, n, giant.shown(giant.made_of(n)), w, h):
            rgb, opacity, _light = colours.compose(source, source.plain, n, box, w, h)
            v, d = colours.display(rgb) * (opacity[:, :, None] > .3), np.zeros((h, w))
            d[:, 1:] = np.abs(np.diff(v, axis=1)).max(2)
            d[1:] = np.maximum(d[1:], np.abs(np.diff(v, axis=0)).max(2))
            sharp += float(area[d > .1].sum())
            every += float(area.sum())
    return sharp >= .005 * every


def _times(giant, picture, parts, listed, soft, height):
    """(how many times as wide and as high a picture is made, the other materials that are made again with it so that all of it
    gets sharper: those that are Sword's and solid)"""
    image = giant.model.images[picture]
    if _texel(giant, picture, height) < FINE or soft and max(image.width, image.height) > 256:
        return (1, 1), []
    fine = _against_sword(giant, picture, parts)
    times = tuple(2 if size <= finer.LARGEST and f < 1.5 else 1 for size, f in zip((image.width, image.height), fine))
    if times == (1, 1):
        return times, []
    more = [n for n in parts if n not in listed and giant.source.blend[n] == 0]
    return (times, more) if _contours(giant, picture, sorted(listed) + more) else ((1, 1), [])


def repaint(giant, wanted):
    """the listed materials' pictures made again, and those doubled whose texels the entrance shows wide"""
    replace.align(giant, [n for n, how in wanted.items() if how.get('align')])
    burning = [n for n, how in wanted.items() if how.get('flame')]
    flames.narrow(giant, burning)
    replace.unlit(giant, burning)
    pictures = {}
    for part in giant.pairs:
        if part.texture is not None and part.source.material not in burning:
            pictures.setdefault(part.texture.image, {}).setdefault(part.source.material, []).append(part)
    height = _height(giant)
    for picture, parts in sorted(pictures.items()):
        listed = [n for n in sorted(parts) if n in wanted]
        soft = any(wanted[n].get('soft') for n in listed)
        times, more = _times(giant, picture, parts, listed, soft, height)
        while listed or more:
            painting = Painting(giant, picture, listed + more, wanted, times, more)
            if times != (1, 1) and painting.strayed > STRAY:
                times, more = (1, 1), []
            elif painting.unlike:
                more = [n for n in more if n not in painting.unlike]
            else:
                _put(giant, picture, painting, listed, more, soft, times)
                break


def _put(giant, picture, painting, listed, more, soft, times):
    if soft:
        replace.soften(giant, picture, painting.new, listed, 256 * times[0])
        return
    if times == (1, 1):
        replace.change(giant, picture, painting.new, painting.own)
    else:
        replace.enlarge(giant, picture, painting.new)
    replace.unlit(giant, [n for n in painting.shining if n in listed])
    if (painting.new[:, :, 3] < 128).any():
        replace.cut_out(giant, [n for n in listed + more if giant.source.info.mats[n]['values'].get('DiscardValuie')])
