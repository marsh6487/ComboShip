"""Read the graphics records used by the supplied Render96 DynOS actors."""
from dataclasses import dataclass, field
import io
import struct

from PIL import Image


@dataclass(frozen=True)
class Pointer:
    name: str
    offset: int


@dataclass
class Actor:
    textures: dict = field(default_factory=dict)
    lights: dict = field(default_factory=dict)
    vertex_arrays: dict = field(default_factory=dict)
    display_lists: dict = field(default_factory=dict)
    geometry: dict = field(default_factory=dict)


def read_actor(contents: bytes, filename: str) -> Actor:
    data = io.BytesIO(contents)
    actor = Actor()

    def take(size):
        value = data.read(size)
        if len(value) != size:
            raise ValueError(f'Truncated {filename} at byte {data.tell()}')
        return value

    def count():
        return struct.unpack('<I', take(4))[0]

    def name():
        return take(take(1)[0]).decode('ascii')

    def word():
        value = take(4)
        if value == b'PNTR':
            return Pointer(name(), count())
        if value == b'FUNC':
            return ('function', count())
        return struct.unpack('<I', value)[0]

    while kind := data.read(1):
        offset = data.tell() - 1
        if kind == b'\0' and not data.read(1):
            break
        label = name()
        if kind == b'\x01':
            actor.lights[label] = take(24)
        elif kind == b'\x02':
            length = take(4)
            if length == b'TEXR':
                actor.textures[label] = actor.textures[name()]
            else:
                image_data = take(struct.unpack('<I', length)[0])
                if image_data:
                    with Image.open(io.BytesIO(image_data)) as image:
                        actor.textures[label] = image.convert('RGBA')
        elif kind == b'\x03':
            actor.vertex_arrays[label] = list(struct.iter_unpack('<hhhHhhbbbB', take(16 * count())))
        elif kind == b'\x04':
            actor.display_lists[label] = [(count(), word()) for _ in range(count())]
        elif kind == b'\x05':
            actor.geometry[label] = [word() for _ in range(count())]
        else:
            raise ValueError(f'Unknown record {kind.hex()} ({label}) at byte {offset} in {filename}')
    return actor
