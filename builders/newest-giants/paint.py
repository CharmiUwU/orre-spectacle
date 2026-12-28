"""One picture of a giant made again from Sword's pictures, for some of the materials that read it."""
import math

import numpy as np

import colours
import finer
import places
import shading
import swordfix
import texels
from swordfix import enc, fold, grown

OFF_BY, FAR_OFF = 12, .08              # (a part that was right has to come out as it was: mean difference of 255, share of texels far off)


def _seam(giant, n, parts, shades, w, h):
    """how much brighter the skin round a panel (an eye's, a mouth's) is than the panel's own shade, smoothly over the panel, so
    that no edge shows; 1 where too few points touch"""
    source, info = giant.source, giant.source.info
    if giant.welds is None:
        giant.welds = {}
        for part in giant.pairs:
            if not part.hidden:
                for v in np.unique(part.triangles):
                    giant.welds.setdefault(tuple(np.round(giant.points[v] / .004).astype(int)), []).append((part, int(v)))
    at, ratios = [], []
    beside = [(x, y, z) for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1)]
    around = np.array([[x, y] for x in (-1.5, 0, 1.5) for y in (-1.5, 0, 1.5)])
    luma = np.array([.2126, .7152, .0722])
    for part in parts:
        (a, b, c, d), _miss = giant.fit(part)
        seen = set()
        for v in np.unique(part.triangles):
            key = tuple(np.round(giant.points[v] / .004).astype(int))
            if key in seen:
                continue
            seen.add(key)
            near = [q for s in beside for q in giant.welds.get((key[0] + s[0], key[1] + s[1], key[2] + s[2]), ())
                    if q[0].source.material != n and q[0] not in parts]
            for other, u in near:
                skin, texture = other.source.material, other.texture
                if texture.image == part.texture.image or info.steps(skin):
                    continue
                if float(giant.normals[u] @ giant.normals[v]) < .9:
                    continue
                if other.index not in giant.skin_colours:
                    picture = giant.look.picture(texture.image)[:, :, :3].astype(np.float32) / 255
                    giant.skin_colours[other.index] = colours.linear(picture)
                (e, f, g, i), _miss = giant.fit(other)
                there = giant.skin_colours[other.index]
                xy = giant.drawn(part, giant.look.uv[v:v + 1].astype(float))
                xy2 = giant.drawn(other, giant.look.uv[u:u + 1].astype(float)) + around / [there.shape[1], there.shape[0]]
                panel = colours.at_points(source, n, np.stack([a * xy[:, 0] + b, c * xy[:, 1] + d], 1))[0]
                own = colours.at_points(source, skin, np.stack([e * xy2[:, 0] + f, g * xy2[:, 1] + i], 1))
                got = colours.sample(there, xy2[:, 0], xy2[:, 1], places.edges(texture))
                if np.abs(colours.display(own) - colours.display(panel)).max() > .06:
                    continue
                shade = colours.sample(shades[:, :, :1], xy[:, 0], xy[:, 1], places.edges(part.texture))[0, 0]
                ratio = float((got @ luma).mean() / max((own @ luma).mean(), 1e-4) / max(shade, 1e-3))
                if .6 < ratio < 1.6:
                    at.append((part, xy[0]))
                    ratios.append(math.log(ratio))
                    break
    if len(ratios) < 6:
        return np.ones((h, w, 1), np.float32)
    y, x = np.mgrid[0:h, 0:w]
    x, y = (x + .5) / w, (y + .5) / h
    total, weight = np.zeros((h, w)), np.full((h, w), 1e-9)
    for (part, q), r in zip(at, ratios):
        for shift in giant.shifts(part):
            u = fold(np.array([q[0] - shift[0]]), 2)[0]
            v = (q[1] - shift[1]) % 1
            for dv in (-1, 0, 1):
                k = 1 / (((x - u) * w / h) ** 2 + (y - v - dv) ** 2 + 1e-4) ** 1.5
                total += k * r
                weight += k
    return np.exp(total / weight)[:, :, None].astype(np.float32)


def _behind(giant, n, back, w, h):
    """what of Sword's lies right behind each texel of a shell (a part laid over another one, triangle for triangle): its
    colour (linear) and its light"""
    source, behind = giant.source, giant.made_of(back)
    total, count = np.zeros((h * w, 4)), np.zeros(h * w)
    points = np.concatenate([giant.points[p.triangles] for p in behind])
    uv = []
    for part in behind:
        (a, b, c, d), _miss = giant.fit(part)
        q = giant.corners(part)
        uv.append(np.stack([a * q[:, :, 0] + b, c * q[:, :, 1] + d], 2))
    uv, middles = np.concatenate(uv), points.mean(1)
    for part in giant.made_of(n):
        own, corners = giant.points[part.triangles], giant.corners(part)
        c = own.mean(1)
        near = np.concatenate([((c[k:k + 256, None] - middles[None]) ** 2).sum(2).argmin(1) for k in range(0, len(c), 256)])
        for j, b in swordfix.spread(corners, w, h, 128):
            t = points[near[j]]
            e1, e2 = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
            r = np.einsum('kc,tcx->tkx', b, own[j]) - t[:, None, 0]
            d11, d12, d22 = (e1 * e1).sum(1), (e1 * e2).sum(1), (e2 * e2).sum(1)
            r1, r2 = np.einsum('tkx,tx->tk', r, e1), np.einsum('tkx,tx->tk', r, e2)
            q = np.maximum(d11 * d22 - d12 * d12, 1e-12)[:, None]
            v = np.clip((d22[:, None] * r1 - d12[:, None] * r2) / q, -.5, 1.5)
            u = np.clip((d11[:, None] * r2 - d12[:, None] * r1) / q, -.5, 1.5)
            z = uv[near[j]]
            at = (z[:, None, 0] * (1 - v - u)[:, :, None] + z[:, None, 1] * v[:, :, None] + z[:, None, 2] * u[:, :, None]).reshape(-1, 2)
            rgb = colours.at_points(source, back, at)
            light = colours.light_at_points(source, back, at)
            texel = places.texels(np.einsum('kc,tcx->tkx', b, corners[j]).reshape(-1, 2), w, h, places.edges(part.texture))
            for k in range(4):
                total[:, k] += np.bincount(texel, rgb[:, k] if k < 3 else light, w * h)
            count += np.bincount(texel, None, w * h)
    # the points fall unevenly on the texels: each takes its neighbours' too
    total, count = colours.blur(total.reshape(h, w, 4), 1), colours.blur(count.reshape(h, w, 1), 1)
    out = colours.spill(total, count, (1, 2, 4))
    return out[:, :, :3], out[:, :, 3]


def _brighter(old, new, on):
    """how much brighter, colour by colour, the picture there was is than a new one, over a dozen texels: a part that was right
    keeps its look, only its contours change"""
    k = colours.blur(on[:, :, None].astype(float), 6)
    a = colours.blur(colours.linear(old[:, :, :3] / 255.) * on[:, :, None], 6)
    b = colours.blur(colours.linear(new[:, :, :3] / 255.) * on[:, :, None], 6)
    return np.where(k > .01, np.clip((a + .002 * k) / np.maximum(b + .002 * k, 1e-6), .7, 1.4), 1.0).astype(np.float32)


def differ(a, b):
    """how far two pictures are apart, texel by texel; clear against solid counts as 255"""
    clear, gone = a[:, :, 3] < 128, b[:, :, 3] < 128
    far = np.abs(a[:, :, :3].astype(int) - b[:, :, :3]).max(2)
    return np.where(clear & gone, 0, np.where(clear != gone, 255, far))


class Painting:
    """new: the picture made again for the materials listed; own: the texels that are theirs; covers: {material: the texels it
    reads}; shining: the materials that shine by themselves; unlike: those of `kept` that would not come out as they were.
    options, by material: `lamp` whether it shines by itself, `flat` without any shade, `cut` the opacity under which it is
    clear, `soft` its opacity stays, `under` and `over` the material that it lies on (mixed here; with `over` it can still go
    away), `before` the shining one behind it, `mirror` a reflection to be added.
    kept: materials that only have to come out sharper, in the look they have. times: how many times as wide and as high"""

    def __init__(self, giant, picture, materials, options, times=(1, 1), kept=()):
        self.giant, self.source, self.options, self.kept = giant, giant.source, options, kept
        image, users = giant.model.images[picture], giant.readers(picture)
        self.w, self.h, self.old = image.width, image.height, giant.look.picture(picture)
        w, h = self.w, self.h
        parts = {}
        for part in users:
            parts.setdefault(part.source.material, []).append(part)
        self.shades = self._shades(users)
        self.covers = {n: places.cover(giant, p, w, h) for n, p in parts.items()}
        self.jobs = [[n, box, area] for n, p in parts.items() if n in materials for box, area in places.boxes(giant, n, p, w, h)]
        self.jobs.sort(key=lambda job: -float(job[2].sum()))
        others = [self.covers[n] for n in parts if n not in materials]
        self.free, self.whose = self._share_out(others)
        self._study(parts)
        self.layers = self.source.plain
        if w > max(self.layers.rgba(job[0], 'Col0Tex').shape[1] for job in self.jobs):
            self.layers = self.source.finer              # (this picture was doubled before)
        self._put_together()
        if times != (1, 1):
            self._enlarge(times, users[0].texture, image.format == texels.CMPR)

    def _shades(self, users):
        """the skins' shading; where only parts lie that the idle does not show, theirs"""
        giant, w, h = self.giant, self.w, self.h
        shown, late = giant.shown(users), [p for p in users if p.hidden]
        shades = shading.shade(giant, shown, w, h)
        if late and len(late) < len(users):
            alone = grown(places.cover(giant, late, w, h), 2) & ~grown(places.cover(giant, shown, w, h), 1)
            shades = np.where(alone[:, :, None], shading.shade(giant, late, w, h), shades)
        return shades

    def _share_out(self, others):
        """(the texels that may change, the number of the job each texel belongs to): the one that reads most of it, and what no
        triangle reads goes with the nearest that does"""
        w, h = self.w, self.h
        rest = np.logical_or.reduce(others) if others else np.zeros((h, w), bool)
        keep, most, whose = grown(rest, 1), np.zeros((h, w)), np.full((h, w), -1)
        for k, (_n, _box, area) in enumerate(self.jobs):
            more = area > most
            whose[more], most[more] = k, area[more]
            keep &= area <= 0
        for _ in range(6 if rest.any() else max(w, h)):
            if (whose >= 0).all():
                break
            for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
                whose = np.where(whose < 0, np.roll(whose, step, axis), whose)
        return ~keep, whose

    def _study(self, parts):
        """what shines by itself, the seams of the panels, what lies behind a shell"""
        giant, w, h, listed = self.giant, self.w, self.h, sorted({job[0] for job in self.jobs})
        self.glow, self.seams, self.backs = {}, {}, {}
        for n in listed:
            how = self.options.get(n, {})
            lowest = how.get('under') or n
            if places.shines(giant, lowest, self.options.get(lowest, {}).get('lamp')):
                area = sum(job[2] for job in self.jobs if job[0] == n)
                self.glow[n] = shading.form(shading.shade(giant, parts[n], w, h, True), area)
            elif self.source.info.steps(n):
                self.seams[n] = _seam(giant, n, parts[n], self.shades, w, h)
            if how.get('before'):
                self.backs[n] = _behind(giant, n, how['before'], w, h)
        self.shining = [n for n in listed if n in self.glow]

    def _paint(self, n, box, w, h, fit=lambda a: a):
        """(the picture of one job, its opacity, its light); fit: brings a soft map to this size"""
        how, source = self.options.get(n, {}), self.source
        rgb, opacity, light = colours.compose(source, self.layers, n, box, w, h)
        shades = fit(self.shades * self.seams[n] if n in self.seams else self.shades)
        glow = fit(self.glow[n]) if n in self.glow else None
        if how.get('mirror') is not None:
            rgb = colours.linear(np.clip(colours.display(rgb) + fit(how['mirror']), 0, 1)).astype(np.float32)
        if how.get('flat'):
            v = shading.finish(rgb, light, np.ones_like(shades) / (1 if glow is None else shading.ROOM), None if glow is None else 1.0)
        else:
            v = shading.finish(rgb, light, shades, glow)
        lower = how.get('under') or how.get('over')
        if lower:                                        # (a see-through layer over a part of the same outline: mixed with it here)
            rgb2, _opacity, light2 = colours.compose(source, self.layers, lower, box, w, h)
            below = shading.finish(rgb2, light2, shades, glow if how.get('under') else None)
            v = v * opacity[:, :, None] + below * (1 - opacity[:, :, None])
            opacity = np.ones_like(opacity) if how.get('under') else opacity
        if n in self.backs:                              # (two lights add up; where the sum fills all three colours it is white)
            back, shine = self.backs[n]
            back, shine, a = np.clip(fit(back), 0, 1), np.clip(fit(shine[:, :, None]), 0, 1), opacity[:, :, None]
            both = (1 - a) * back * (1 + shine) + a * rgb * (1 + light[:, :, None])
            opacity = opacity * (1 - np.clip(both.min(2), 0, 1))
        if not how.get('soft'):
            cut = how.get('cut', .5 if how.get('over') else source.info.mats[n]['values'].get('DiscardValuie') or 0)
            opacity = np.where(opacity >= cut, 1.0, 0.0) if cut else np.ones_like(opacity)
        return enc(v, opacity), opacity, light

    def _put_together(self):
        """every texel from the job that it belongs to; where several read it, from the one nearest to the picture there was"""
        old, w, h = self.old, self.w, self.h
        self.gains, off, painted = {}, {}, []
        for k, (n, box, area) in enumerate(self.jobs):
            a, opacity, light = self._paint(n, box, w, h)
            if n in self.kept:
                on = (area > 0) & (a[:, :, 3] >= 128) & (old[:, :, 3] >= 128) & (light < .5)
                self.gains[k] = _brighter(old, a, on)
                a = self._gained(a, self.gains[k], opacity, light)
                far = np.abs(a[:, :, :3].astype(int) - old[:, :, :3]).max(2)[on]
                if len(far):
                    off[n] = max(off.get(n, (0, 0)), (float(far.mean()), float((far > 60).mean())))
            painted.append(a)
        self.unlike = [n for n, (mean, much) in off.items() if mean > OFF_BY or much > FAR_OFF]
        read = [area > 0 for _n, _box, area in self.jobs]
        many = sum(r.astype(int) for r in read) > 1
        if many.any():
            far = np.stack([np.where(r, differ(a, old), 999) for a, r in zip(painted, read)])
            self.whose = np.where(many, np.argmin(far, 0), self.whose)
        self.new, self.own = old.copy(), np.zeros((h, w), bool)
        for k, a in enumerate(painted):
            on = (self.whose == k) & self.free
            self.new[on] = a[on]
            self.own |= on

    def _gained(self, a, gain, opacity, light):
        rgb = colours.linear(a[:, :, :3] / 255.) * np.where(light[:, :, None] < .5, gain, 1)
        return enc(np.clip(rgb, 0, 1).astype(np.float32), opacity)

    def _enlarge(self, times, texture, cut):
        """the picture at a larger size: what is not painted anew is doubled as it is. self.strayed: the share of texels that would
        look otherwise than at the plain size"""
        w, h, plain = self.w, self.h, self.new.astype(float)
        new = np.round(finer.doubled(self.old / 255., places.edges(texture), times) * 255).clip(0, 255).astype(np.uint8)
        if cut:
            new[:, :, 3] = np.where(new[:, :, 3] >= 128, 255, 0)
        self.layers = self.source.finer

        def fit(a):
            return finer.smooth(a, times)
        for k, (n, box, _area) in enumerate(self.jobs):
            on = np.repeat(np.repeat((self.whose == k) & self.free, times[0], 1), times[1], 0)
            if on.any():
                a, opacity, light = self._paint(n, box, w * times[0], h * times[1], fit)
                if k in self.gains:
                    a = self._gained(a, np.clip(fit(self.gains[k]), .7, 1.4), opacity, light)
                new[on] = a[on]
        far = np.abs(colours.blur(new.reshape(h, times[1], w, times[0], 4).mean((1, 3)) - plain, 2)).max(2)
        on = self.own & ~grown(~self.own, 3) & (colours.blur(plain[:, :, 3:], 2)[:, :, 0] > 8)
        self.strayed = float((far[on] > 16).mean()) if on.any() else 0.0
        self.new = new
