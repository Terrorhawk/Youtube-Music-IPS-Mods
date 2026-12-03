"""Check room for adding LC_CODE_SIGNATURE without moving executable sections."""
import json
import struct
import sys
from pathlib import Path


def check(data):
    if data[:4] != b'\xcf\xfa\xed\xfe':
        raise ValueError('Expected thin little-endian Mach-O 64')
    count, size = struct.unpack_from('<II', data, 16)
    end = 32 + size
    p, offsets, has_signature = 32, [], False
    for _ in range(count):
        cmd, length = struct.unpack_from('<II', data, p)
        if length < 8 or p + length > end:
            raise ValueError('Invalid load command')
        has_signature |= cmd == 0x1d
        if cmd == 0x19:
            for j in range(struct.unpack_from('<I', data, p + 64)[0]):
                offset = struct.unpack_from('<I', data, p + 72 + j * 80 + 48)[0]
                if offset:
                    offsets.append(offset)
        p += length
    if p != end or not offsets:
        raise ValueError('Invalid command table or missing sections')
    first = min(offsets)
    gap = first - end
    if gap < 16 or any(data[end:end + 16]):
        raise ValueError(f'No safe space for LC_CODE_SIGNATURE: {gap} header bytes')
    # Exercise the exact 16-byte header insertion that failed in test02.
    # This is a structural check, not a cryptographic signing operation.
    simulated = bytearray(data)
    signature_offset = (len(data) + 15) & ~15
    simulated[end:end + 16] = struct.pack('<4I', 0x1d, 16, signature_offset, 17864)
    struct.pack_into('<II', simulated, 16, count + 1, size + 16)
    if simulated[first:] != data[first:]:
        raise ValueError('Signature command insertion modified executable sections')
    return {'header_end': end, 'first_section': first, 'free_header_bytes': gap,
            'signature_command_bytes': 16, 'existing_signature_command': has_signature,
            'header_insertion_preserves_sections': True,
            'cryptographic_signing_tested': False}


if __name__ == '__main__':
    print(json.dumps(check(Path(sys.argv[1]).read_bytes()), indent=2))
