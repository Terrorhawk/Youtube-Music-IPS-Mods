"""Repackage the user's existing decrypted IPA for a separate installation smoke test.
No code injection, code execution, decryption or signing is performed.
"""
import hashlib
import json
import plistlib
import sys
import zipfile
from pathlib import Path
from inspect_ipa import inspect

def build(source, target):
    if source.resolve() == target.resolve() or target.exists():
        raise ValueError('Output must be a new file; refusing overwrite')
    checked = inspect(source)
    main = next(b for b in checked['binary_images'] if b['path'] == checked['main_executable'])
    if any(a['encrypted'] for a in main['architectures']):
        raise ValueError('Main executable is encrypted')
    root = checked['main_executable'].rsplit('/', 1)[0] + '/'
    removed = []
    target.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(source) as archive, zipfile.ZipFile(target, 'x', compression=zipfile.ZIP_DEFLATED) as output:
        for member in archive.infolist():
            name = member.filename
            relative = name[len(root):] if name.startswith(root) else None
            if relative is None or relative.startswith(('Watch/', 'PlugIns/', 'com.apple.WatchPlaceholder/')) or \
                    '/_CodeSignature/' in name or relative == 'embedded.mobileprovision':
                if not member.is_dir():
                    removed.append(name)
                continue
            data = archive.read(member)
            if relative == 'Info.plist':
                info = plistlib.loads(data)
                info['CFBundleIdentifier'] = 'eu.interactiveplaylist.ytm.baseline'
                info['CFBundleDisplayName'] = 'IPS YTM Basis'
                info['CFBundleName'] = 'IPS YTM Basis'
                # Avoid collisions with the official app's universal/custom link handlers.
                info.pop('CFBundleURLTypes', None)
                data = plistlib.dumps(info, fmt=plistlib.FMT_BINARY)
            output.writestr(member, data, compress_type=zipfile.ZIP_DEFLATED)
    result = inspect(target)
    if result['zip_crc_error'] or any(a['encrypted'] for b in result['binary_images'] for a in b['architectures']):
        raise ValueError('Output verification failed')
    if any('/Watch/' in b['path'] or '/PlugIns/' in b['path'] for b in result['binary_images']):
        raise ValueError('Unexpected extension in output')
    # App Store exports may contain Watch placeholders without Mach-O binaries.
    # They still trigger companion-ID validation during iOS installation.
    with zipfile.ZipFile(target) as output:
        for name in output.namelist():
            if '/com.apple.WatchPlaceholder/' in name or '/Watch/' in name:
                raise ValueError('Unexpected Watch content in iPad-only output')
            if name.endswith('/Info.plist'):
                info = plistlib.loads(output.read(name))
                if 'WKCompanionAppBundleIdentifier' in info or info.get('WKWatchKitApp'):
                    raise ValueError('Watch companion plist left in iPad-only output')
    if result['app']['CFBundleIdentifier'] != 'eu.interactiveplaylist.ytm.baseline':
        raise ValueError('Separate app identity missing')
    # Executable bytes must remain exactly the supplied source bytes.
    with zipfile.ZipFile(source) as original, zipfile.ZipFile(target) as built:
        if hashlib.sha256(original.read(checked['main_executable'])).digest() != \
                hashlib.sha256(built.read(result['main_executable'])).digest():
            raise ValueError('Executable unexpectedly changed')
    manifest = {'type':'installation-smoke-test-only', 'source_sha256':checked['sha256'],
        'output_sha256':result['sha256'], 'output_bytes':result['bytes'], 'app':result['app'],
        'binary_count':len(result['binary_images']), 'removed_files':removed,
        'signed':False, 'remote_module':False, 'ad_background_tweaks':False,
        'executable_unchanged':True, 'original_url_handlers_removed':True,
        'limitations':['Not compiled or tested on device',
            'Google login and app-group-dependent functions may fail with a changed bundle ID',
            'iLoader must sign this IPA; installation success is not yet established']}
    target.with_suffix('.manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')


if __name__ == '__main__':
    build(Path(sys.argv[1]),Path(sys.argv[2]))
