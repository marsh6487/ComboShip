#!/usr/bin/env python3
"""Prepare the required OoT sound banks for the 2Ship Darunia's Joy catalog.

Pass the original OoT O2R extraction and a destination, then verify the output
against the packaged sequence catalog. Only referenced banks and the samples
they reference are bundled. Sample data and bank metadata stay identical.
"""

import argparse
import hashlib
from pathlib import Path
import struct
from zipfile import ZipFile, ZIP_DEFLATED

from darunias_joy import PACK_PATH as TRACK_ARCHIVE, RESOURCE_HEADER_SIZE, load as load_tracks
from darunias_joy import payload_hash, write_archive


BANK_ARCHIVE = Path('combo/assets/music/darunias_joy_banks.o2r')
SOURCE_SHA256 = 'ea80d61b223ee38075fe5383b652998f3b08164e903134922f63f205d995717b'
SOURCE_FONT_PREFIX = 'audio/fonts/'
SOURCE_SAMPLE_PREFIX = 'audio/samples/'
FONT_PREFIX = 'custom/fonts/darunias-joy/'
SAMPLE_PREFIX = 'custom/darunias-joy/audio/samples/'
FONT_HEADER = struct.pack('<4x4sI', b'TFSO', 2)
FONT_METADATA = struct.Struct('<i8xIII')
SAMPLE_HEADER = struct.pack('<4x4sI', b'PMSO', 2)
U32 = struct.Struct('<I')
SAMPLE_COUNT = 433
PAYLOAD_SIZE = 4589671
PAYLOAD_SHA256 = '5ae1b985bb8b9d0caef6cd9c2fffbedfda4f84fb26e0e416ae5fc377f8b84218'


def relative_name(path, prefix):
    name = path.removeprefix(prefix)
    if name == path or not name or name in ('.', '..') or '/' in name or '\\' in name:
        raise ValueError('Unexpected audio resource path: ' + path)
    return name


def font_references(path, blob):
    # The OoT Torch writer and the 2Ship AudioSoundFont V2 reader agree on this
    # layout. Collect the length-prefixed sample paths without changing any
    # other bytes, including the original font index, envelopes and tuning.
    if blob[:12] != FONT_HEADER or len(blob) < RESOURCE_HEADER_SIZE + FONT_METADATA.size:
        raise ValueError('Expected AudioSoundFont V2 data: ' + path)
    index, drums, instruments, effects = FONT_METADATA.unpack_from(blob, RESOURCE_HEADER_SIZE)
    cursor = RESOURCE_HEADER_SIZE + FONT_METADATA.size
    references = []

    def read(size):
        nonlocal cursor
        end = cursor + size
        if end > len(blob):
            raise ValueError('Truncated soundfont: ' + path)
        field = blob[cursor:end]
        cursor = end
        return field

    def read_sample():
        read(1)  # Sample presence flag.
        start = cursor
        length, = U32.unpack(read(U32.size))
        sample_path = read(length).decode('utf-8')
        if sample_path:
            references.append((start, cursor, sample_path))
        read(4)  # Tuning.

    def read_envelope():
        count, = U32.unpack(read(U32.size))
        read(count * 4)  # Delay and argument, both int16.

    def read_optional_sample():
        flag, = read(1)
        if flag > 1:
            raise ValueError('Invalid soundfont sample entry flag: ' + path)
        if flag:
            read_sample()

    for _ in range(drums):
        read(3)  # Release rate, pan, loaded flag.
        read_envelope()
        read_sample()

    for _ in range(instruments):
        read(5)  # Valid, loaded, low range, high range, release rate.
        read_envelope()
        for _ in range(3):  # Low, normal, and high note ranges.
            read_optional_sample()

    for _ in range(effects):
        read_optional_sample()

    if cursor != len(blob):
        raise ValueError('Unexpected data at the end of soundfont: ' + path)
    return index, references


def rebase_font(path, blob, from_prefix, to_prefix):
    index, references = font_references(path, blob)
    cursor = 0
    output = bytearray()
    for start, end, reference in references:
        rebased = (to_prefix + relative_name(reference, from_prefix)).encode('utf-8')
        output.extend(blob[cursor:start])
        output.extend(U32.pack(len(rebased)))
        output.extend(rebased)
        cursor = end
    output.extend(blob[cursor:])
    return index, bytes(output), {path for _, _, path in references}


def verify_sample(path, blob):
    # V2 samples contain the ADPCM payload inline, with no external Path.
    if blob[:12] != SAMPLE_HEADER or len(blob) < RESOURCE_HEADER_SIZE + 36:
        raise ValueError('Expected AudioSample V2 data: ' + path)
    codec = blob[RESOURCE_HEADER_SIZE]
    sample_size, = U32.unpack_from(blob, RESOURCE_HEADER_SIZE + 4)
    loop_start = RESOURCE_HEADER_SIZE + 8 + sample_size
    if codec not in (0, 3) or not sample_size or loop_start + 28 > len(blob):
        raise ValueError('Invalid sample payload: ' + path)
    state_count, = U32.unpack_from(blob, loop_start + 12)
    book_start = loop_start + 16 + state_count * 2
    if state_count > 16 or book_start + 12 > len(blob):
        raise ValueError('Invalid sample loop: ' + path)
    order, predictors, coefficients = struct.unpack_from('<III', blob, book_start)
    if coefficients != order * predictors * 8 or book_start + 12 + coefficients * 2 != len(blob):
        raise ValueError('Invalid sample ADPCM book: ' + path)


def collect(donor, required_fonts):
    if hashlib.sha256(donor.read_bytes()).hexdigest() != SOURCE_SHA256:
        raise ValueError('The OoT extraction differs from the pinned source')
    resources = {}
    referenced_samples = set()
    font_ids = set()
    with ZipFile(donor) as source:
        for info in source.infolist():
            if not info.filename.startswith(SOURCE_FONT_PREFIX):
                continue
            blob = source.read(info)
            index, = struct.unpack_from('<i', blob, RESOURCE_HEADER_SIZE)
            if index not in required_fonts:
                continue
            if index in font_ids:
                raise ValueError(f'Duplicate OoT soundfont ID {index}')
            _, rebased, references = rebase_font(info.filename, blob, SOURCE_SAMPLE_PREFIX, SAMPLE_PREFIX)
            font_ids.add(index)
            resources[FONT_PREFIX + relative_name(info.filename, SOURCE_FONT_PREFIX)] = rebased
            referenced_samples.update(references)

        if font_ids != required_fonts:
            raise ValueError(f'Missing OoT soundfont IDs {sorted(required_fonts - font_ids)}')
        for path in referenced_samples:
            rebased = SAMPLE_PREFIX + relative_name(path, SOURCE_SAMPLE_PREFIX)
            try:
                blob = source.read(path)
            except KeyError as error:
                raise ValueError('Missing referenced OoT sample: ' + path) from error
            verify_sample(path, blob)
            resources[rebased] = blob
    return resources


def load(archive, required_fonts):
    with ZipFile(archive) as source:
        entries = source.infolist()
        if (len(entries) != len(required_fonts) + SAMPLE_COUNT
                or sum(info.file_size for info in entries) != PAYLOAD_SIZE
                or any(info.compress_type != ZIP_DEFLATED for info in entries)):
            raise ValueError("Unexpected Darunia's Joy bank archive contents")
        resources = {info.filename: source.read(info) for info in entries}

    addressed_samples = set()
    packaged_samples = set()
    font_ids = set()
    for path, blob in resources.items():
        if path.startswith(FONT_PREFIX):
            relative_name(path, FONT_PREFIX)
            index, references = font_references(path, blob)
            if index in font_ids:
                raise ValueError(f'Duplicate packaged soundfont ID {index}')
            font_ids.add(index)
            for _, _, sample in references:
                relative_name(sample, SAMPLE_PREFIX)
                addressed_samples.add(sample)
        else:
            relative_name(path, SAMPLE_PREFIX)
            verify_sample(path, blob)
            packaged_samples.add(path)
    if font_ids != required_fonts or addressed_samples != packaged_samples or payload_hash(resources) != PAYLOAD_SHA256:
        raise ValueError("Darunia's Joy banks or sample dependencies differ from the supplied extraction")
    return resources


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('donor', type=Path, help='Original OoT O2R extraction')
    parser.add_argument('archive', type=Path, help='Destination 2Ship sound bank O2R')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    required_fonts = {blob[-1] for blob in load_tracks(root / TRACK_ARCHIVE).values()}
    write_archive(args.archive, collect(args.donor, required_fonts), lambda path: load(path, required_fonts))


if __name__ == '__main__':
    main()
