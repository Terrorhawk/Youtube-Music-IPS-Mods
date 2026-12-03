"""Read-only IPA inspection. Never extracts or executes archived files."""
import hashlib
import json
import plistlib
import struct
import sys
import zipfile
from pathlib import Path

MAGIC = {b'\xcf\xfa\xed\xfe': ('<', 32), b'\xce\xfa\xed\xfe': ('<', 28),
         b'\xfe\xed\xfa\xcf': ('>', 32), b'\xfe\xed\xfa\xce': ('>', 28)}
FAT = {b'\xca\xfe\xba\xbe': ('>', False), b'\xbe\xba\xfe\xca': ('<', False),
       b'\xca\xfe\xba\xbf': ('>', True), b'\xbf\xba\xfe\xca': ('<', True)}

def macho(data):
    magic = data[:4]
    if magic in FAT:
        endian, wide = FAT[magic]
        count = struct.unpack_from(endian + 'I', data, 4)[0]
        if count > 32:
            raise ValueError('Invalid architecture count')
        result = []
        for i in range(count):
            pos = 8 + i * (32 if wide else 20)
            offset, size = struct.unpack_from(endian + ('QQ' if wide else 'II'), data, pos + 8)
            if offset + size > len(data):
                raise ValueError('Architecture outside binary')
            result.extend(macho(data[offset:offset + size]))
        return result
    if magic not in MAGIC:
        raise ValueError('Not a Mach-O image')
    endian, header = MAGIC[magic]
    cpu, subtype, filetype, count, command_bytes, flags = struct.unpack_from(endian + '6I', data, 4)
    end = header + command_bytes
    if end > len(data) or count > 65536:
        raise ValueError('Invalid load commands')
    encrypted, libraries, rpaths = [], [], []
    pos = header
    for _ in range(count):
        if pos + 8 > end:
            raise ValueError('Truncated command')
        cmd, size = struct.unpack_from(endian + 'II', data, pos)
        if size < 8 or pos + size > end:
            raise ValueError('Invalid command size')
        if cmd in (0x21, 0x2C):
            if size < 20:
                raise ValueError('Invalid encryption command')
            encrypted.append(struct.unpack_from(endian + 'I', data, pos + 16)[0])
        if cmd in (0xC, 0x80000018, 0x8000001F, 0x80000023, 0x8000001C):
            string_offset = struct.unpack_from(endian + 'I', data, pos + 8)[0]
            if not 12 <= string_offset < size:
                raise ValueError('Invalid load-command string')
            value = data[pos + string_offset:pos + size].split(b'\0')[0].decode('utf-8', 'replace')
            (rpaths if cmd == 0x8000001C else libraries).append(value)
        pos += size
    return [{'cpu': hex(cpu), 'arm64': cpu == 0x100000C, 'filetype': filetype,
             'cryptids': encrypted, 'encrypted': any(encrypted), 'libraries': libraries, 'rpaths': rpaths}]

def inspect(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    result = {'file': path.name, 'bytes': path.stat().st_size, 'sha256': digest.hexdigest()}
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        if len(names) != len(set(names)):
            raise ValueError('Duplicate ZIP member names')
        if sum(x.file_size for x in archive.infolist()) > 2 * 1024**3:
            raise ValueError('Archive exceeds inspection limit')
        roots = [n for n in names if n.startswith('Payload/') and n.endswith('.app/Info.plist') and n.count('/') == 2]
        if len(roots) != 1:
            raise ValueError(f'Expected one top-level app, found {len(roots)}')
        info_path = roots[0]
        app = plistlib.loads(archive.read(info_path))
        root = info_path[:-len('Info.plist')]
        result['app'] = {k: app.get(k) for k in ['CFBundleIdentifier', 'CFBundleDisplayName',
            'CFBundleShortVersionString', 'CFBundleVersion', 'MinimumOSVersion', 'UIDeviceFamily',
            'UIBackgroundModes', 'CFBundleExecutable', 'CFBundleSupportedPlatforms']}
        result['main_executable'] = root + app['CFBundleExecutable']
        result['binary_images'] = []
        result['embedded_packages'] = []
        result['named_injection_candidates'] = [n for n in names if n.endswith('.dylib')]
        for entry in archive.infolist():
            if entry.is_dir():
                continue
            if entry.filename.endswith('/Info.plist') and entry.filename != info_path:
                try:
                    pi = plistlib.loads(archive.read(entry))
                    result['embedded_packages'].append({'path': entry.filename, 'id': pi.get('CFBundleIdentifier'),
                        'version': pi.get('CFBundleShortVersionString'), 'minimum_os': pi.get('MinimumOSVersion')})
                except (ValueError, plistlib.InvalidFileException):
                    pass
            with archive.open(entry) as stream:
                prefix = stream.read(4)
            if prefix not in MAGIC and prefix not in FAT:
                continue
            if entry.file_size > 512 * 1024**2:
                raise ValueError('Binary exceeds inspection limit')
            result['binary_images'].append({'path': entry.filename, 'bytes': entry.file_size,
                                            'architectures': macho(archive.read(entry))})
        result['zip_crc_error'] = archive.testzip()
    return result

if __name__ == '__main__':
    path = Path(sys.argv[1]).resolve()
    output = Path(sys.argv[2])
    report = inspect(path)
    output.write_text(json.dumps(report, indent=2), encoding='utf-8')
    main = next(x for x in report['binary_images'] if x['path'] == report['main_executable'])
    print(json.dumps({'file': report['file'], 'sha256': report['sha256'], 'app': report['app'],
        'main': main, 'binary_count': len(report['binary_images']),
        'dylibs': report['named_injection_candidates'], 'zip_crc_error': report['zip_crc_error']}, indent=2))
