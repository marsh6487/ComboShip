#!/usr/bin/env python3
"""Repack the supplied Darunia's Joy sequences under their opt-in resource path.

Extract the original MPQ's custom/music directory and pass it as INPUT. The
source daruniasjoy.otr has SHA-256
626054f420a46e76973adea2d8a65a039e82aadf39a2fb515df1ad07368538f0.
The packaged entries retain their OoT font references. Barrel Volcano gets a
one-byte tail-call fix so its final layer stays within the runtime stack.
"""

import argparse
import hashlib
import os
from pathlib import Path
import struct
import tempfile
import zipfile


PACK_PATH = Path('combo/assets/music/darunias_joy.o2r')
TRACK_PREFIX = 'custom/music/darunias-joy/'
TRACK_COUNT = 1374
FANFARE_COUNT = 127
PAYLOAD_SIZE = 6118700
PAYLOAD_SHA256 = '05987cbb2d22ee1a9f4b4ed35505606f4b790df7029f10d35dff7f3668e5a349'
RESOURCE_HEADER_SIZE = 64
SEQUENCE_HEADER = struct.pack('<4x4sI', b'QESO', 2)
SEQUENCE_FOOTER = struct.Struct('<BBBIB')
BARREL_VOLCANO_SHA256 = '0613d5105bc39d9bde0e5c436dc8346e4ffb83e5e8dd265504d940ea70047009'


def verify(tracks):
    if len(tracks) != TRACK_COUNT or sum(map(len, tracks.values())) != PAYLOAD_SIZE:
        raise ValueError("Darunia's Joy sequence count or total size differs from the source")

    fanfares = 0
    for name, blob in sorted(tracks.items()):
        title = name.removeprefix(TRACK_PREFIX)
        if (title == name or title != title.strip() or '/' in title or '\\' in title
                or not title.endswith(('_bgm', '_fanfare'))):
            raise ValueError('Invalid Darunia\'s Joy track path: ' + name)
        if blob[:12] != SEQUENCE_HEADER or len(blob) < RESOURCE_HEADER_SIZE + 4 + SEQUENCE_FOOTER.size:
            raise ValueError('Expected AudioSequence V2 data: ' + name)
        sequence_size, = struct.unpack_from('<I', blob, RESOURCE_HEADER_SIZE)
        footer_offset = RESOURCE_HEADER_SIZE + 4 + sequence_size
        if not sequence_size or footer_offset + SEQUENCE_FOOTER.size != len(blob):
            raise ValueError('Invalid sequence length: ' + name)
        sequence_id, medium, cache_policy, fonts, font_id = SEQUENCE_FOOTER.unpack_from(blob, footer_offset)
        is_fanfare = name.endswith('_fanfare')
        if sequence_id != 0 or medium != 2 or cache_policy != (1 if is_fanfare else 2) or fonts != 1 or font_id > 35:
            raise ValueError('Unexpected sequence playback metadata: ' + name)

        fanfares += is_fanfare

    if fanfares != FANFARE_COUNT or payload_hash(tracks) != PAYLOAD_SHA256:
        raise ValueError("Darunia's Joy tracks differ from the supplied pack")


def payload_hash(resources):
    manifest = hashlib.sha256()
    for name, blob in sorted(resources.items()):
        manifest.update(name.encode('utf-8') + b'\x00')
        manifest.update(hashlib.sha256(blob).digest())
    return manifest.hexdigest()


def load(archive):
    with zipfile.ZipFile(archive) as source:
        entries = source.infolist()
        if len(entries) != TRACK_COUNT or any(info.compress_type != zipfile.ZIP_DEFLATED for info in entries):
            raise ValueError("Darunia's Joy must be a deflated sequence archive")
        if sum(info.file_size for info in entries) != PAYLOAD_SIZE:
            raise ValueError("Unexpected Darunia's Joy uncompressed size")
        tracks = {info.filename: source.read(info) for info in entries}
    verify(tracks)
    return tracks


def pack(source_music, archive):
    tracks = {}
    for path in source_music.iterdir():
        if not path.is_file() or path.is_symlink():
            raise ValueError('Expected an extracted music file: ' + str(path))
        name = path.name
        # This one filename ends in "_bgm " in the OTR, but its cache
        # policy matches the other fanfares. Keep the sequence bytes intact.
        if name == 'The Legend of Zelda: Twilight Princess - Boss Defeated_bgm ':
            name = name.removesuffix('_bgm ') + '_fanfare'
        path_in_archive = TRACK_PREFIX + name
        if path_in_archive in tracks:
            raise ValueError('Duplicate track: ' + path_in_archive)
        blob = path.read_bytes()
        if name == 'Super Mario RPG - Barrel Volcano_bgm':
            # The call is followed by end, so a jump to the same target
            # preserves the events without overflowing the layer call stack.
            tail_call = 0x12CD
            if (hashlib.sha256(blob).hexdigest() != BARREL_VOLCANO_SHA256
                    or blob[tail_call:tail_call + 4] != bytes.fromhex('FC 12 9C FF')):
                raise ValueError('Unexpected Barrel Volcano sequence data')
            blob = blob[:tail_call] + b'\xFB' + blob[tail_call + 1:]
        tracks[path_in_archive] = blob
    verify(tracks)
    write_archive(archive, tracks, load)


def write_archive(archive, resources, read_archive):
    archive.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.darunias-joy-', dir=archive.parent) as directory:
        temporary = Path(directory) / archive.name
        with zipfile.ZipFile(temporary, 'w', allowZip64=False) as output:
            for name, blob in sorted(resources.items()):
                info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                info.create_system = 3
                info.external_attr = 0o100644 << 16
                output.writestr(info, blob, compresslevel=9)
        if read_archive(temporary) != resources:
            raise ValueError("Packed Darunia's Joy resources changed during write")
        os.replace(temporary, archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source_music', type=Path, metavar='INPUT',
                        help="Extracted Darunia's Joy custom/music directory")
    parser.add_argument('archive', type=Path, metavar='O2R', help='Destination O2R archive')
    args = parser.parse_args()
    pack(args.source_music, args.archive)


if __name__ == '__main__':
    main()
