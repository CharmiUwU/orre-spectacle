"""A trainer as it is drawn: the surfaces of its source model with their pictures, and its points in the pose it stands in."""
import numpy as np

FLIP = np.array([1, 1, -1.])                        # the source models look along -z


class Pose:
    """where each joint of the battle model is and how it is turned (4 x 4 numbers, column by column)"""

    def __init__(self, names, world):
        self.number = {name: j for j, name in enumerate(names) if name}
        self.world = np.array(world)
        self.matrices = self.world.reshape(-1, 4, 4).transpose(0, 2, 1)

    def of(self, name):
        return self.world[self.number[name]]


class Figure:
    def __init__(self, model, materials):
        """materials: for each the settings, the triangles, the picture, how each triangle is drawn (2: as glass), and which of them are
        shown only from the side they look to"""
        self.model, self.uvs, self.parts = model, model.uvs, []
        self.used = np.zeros(len(model.points), bool)
        for material, triangles, picture, kinds, own_side in materials:
            if material.alpha < .999:
                picture = np.concatenate([picture[..., :3], np.round(picture[..., 3:] * material.alpha).astype(np.uint8)], 2)
            self.parts.append((triangles, picture, kinds, own_side))
            self.used[triangles.ravel()] = True
        main = model.joints[np.arange(len(model.points)), model.weights.argmax(1)]
        self.head = np.array([self.on('Head', j) for j in range(len(model.names))])[main]
        self.jaw = np.array([name in ('LowerJaw', 'LowerLip') for name in model.names])[main]
        self.on_neck = np.array([name != 'Neck' and self.on('Neck', j) for j, name in enumerate(model.names)])[main]

    def on(self, name, j):
        """is joint j the one of this name, or does it hang on that one?"""
        while j >= 0 and self.model.names[j] != name:
            j = self.model.parents[j]
        return j >= 0

    def posed(self, pose):
        """points and normals: each goes along with its joints, or with the next one above where the battle model has left out a joint"""
        model, places = self.model, self.model.places * FLIP
        moves = np.zeros((len(model.names), 3, 4))
        for j, move in enumerate(moves):
            while j >= 0 and model.names[j] not in pose.number:
                j = model.parents[j]
            to, place = (pose.matrices[pose.number[model.names[j]]], places[j]) if j >= 0 else (np.eye(4), np.zeros(3))
            move[:, :3] = to[:3, :3]
            move[:, 3] = to[:3, 3] - to[:3, :3] @ place
        blend = np.einsum('vk,vkij->vij', model.weights, moves[model.joints])
        turn = blend[:, :, :3]
        return np.einsum('vij,vj->vi', turn, model.points * FLIP) + blend[:, :, 3], np.einsum('vij,vj->vi', turn, model.normals * FLIP)
