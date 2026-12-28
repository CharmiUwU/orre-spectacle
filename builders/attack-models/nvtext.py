"""The assembly text inside Sword's compiled model shaders (*.bnsh_fsh: pixels, *.bnsh_vsh: vertices)."""
import re


def text(path, kind='fp'):
    with open(path, 'rb') as f:
        data = f.read()
    out = []
    for start in re.finditer(rb'!!NV' + kind.encode() + rb'5\.0', data):
        end = re.compile(rb'\nEND[\n\x00]').search(data, start.start())
        out.append(data[start.start():end.start() + 4].decode('latin1'))
    return out
