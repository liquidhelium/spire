"""Build an unsigned arm64 iOS IPA for SideStore sideloading.

Run on macOS (e.g. GitHub Actions `macos-latest`):
    python3 ios/build.py

Local dry-run verification on Windows/Linux (patches + asset staging + IPA verification):
    python ios/build.py --verify-local
"""
from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import file_digest
import json
import os
from pathlib import Path
import plistlib
import shutil
import stat
import subprocess
import sys
import tempfile
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BUILD = ROOT / 'build'
OUT = BUILD / 'ios'
DEPS = BUILD / 'ios-deps'
COCOS = DEPS / 'cocos'

COCOS_URL = 'https://codeload.github.com/cocos2d/cocos2d-x/tar.gz/refs/tags/cocos2d-x-4.0'
COCOS_SHA256 = 'b6e5a6d7036fec2c7031c10ba7d56901eef018a20b406a84f09a28435655c332'
EXTERNAL_URL = 'https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/archive/refs/tags/metal-support-22.zip'
EXTERNAL_SHA256 = '721c0588f10c7e445d4b4103efcf3869203fffa9bf7836deb3c6bb51b2f8a764'

EXPECTED_BGM_STEMS = (
    'into_the_unknown',
    'engi_explore',
    'deepspace_explore',
    'debris_battle',
    'advance_australia',
    'the_ambush',
    'the_swindle',
    'civil_explore',
    'shallows',
    'good_riddance',
    'something_big_is_coming',
    'bf_mayhem_view',
    'battle_victorious',
)

ICON_SPECS = (
    ('AppIcon60x60@2x.png', 120),
    ('AppIcon60x60@3x.png', 180),
    ('AppIcon76x76@2x~ipad.png', 152),
)


def run(*args, cwd: Path = OUT):
    subprocess.run([str(a) for a in args], check=True, cwd=cwd)


def dependency(name: str, url: str, digest: str, destination: Path):
    """Download and verify the same immutable Cocos2d-x 4.0 archives used by desktop/Android."""
    archive = DEPS / name
    stamp = DEPS / (name + '.sha256')
    if stamp.exists() and stamp.read_text(encoding='utf-8').strip() == digest and (destination / 'CMakeLists.txt').exists():
        return
    if not archive.exists():
        partial = DEPS / (name + '.part')
        run('curl', '-fL', url, '-o', partial)
        partial.replace(archive)
    with archive.open('rb') as stream:
        if file_digest(stream, 'sha256').hexdigest() != digest:
            raise SystemExit(f'Checksum mismatch: {archive}')
    destination.mkdir(exist_ok=True, parents=True)
    run('tar', '-xf', archive, '-C', destination, '--strip-components', '1', '--exclude=*/linux-specific/*')
    stamp.write_text(digest, encoding='utf-8')


def _replace_once(source: str, original: str, patched: str, label: str) -> str:
    count = source.count(original) + source.count(patched)
    if count != 1:
        raise RuntimeError(f'{label}: missing or ambiguous patch context in Cocos2d-x 4.0 (matches={count})')
    return source.replace(original, patched)


def _patch_cocos_config_depend(source: str) -> str:
    # Xcode 12+ iOS SDK ships .tbd stubs rather than /usr/lib/*.dylib on disk.
    original = (
        '                 ${COCOS_APPLE_LIBS}\n'
        '                 "/usr/lib/libz.dylib"\n'
        '                 "/usr/lib/libiconv.dylib"\n'
        '                 )'
    )
    patched = (
        '                 ${COCOS_APPLE_LIBS}\n'
        '                 z\n'
        '                 iconv\n'
        '                 )'
    )
    return _replace_once(source, original, patched, 'CocosConfigDepend.cmake')


def _patch_apple_audio_player(source: str) -> str:
    # Avoid hard abort if AVAudioSession is temporarily inactive during an iOS interruption.
    original = (
        '        ALint state;\n'
        '        alGetSourcei(_alSource, AL_SOURCE_STATE, &state);\n'
        '        assert(state == AL_PLAYING);'
    )
    patched = (
        '        ALint state;\n'
        '        alGetSourcei(_alSource, AL_SOURCE_STATE, &state);\n'
        '        if (state != AL_PLAYING)\n'
        '        {\n'
        '            ALOGE("%s: alSourcePlay state=%x", __PRETTY_FUNCTION__, state);\n'
        '            break;\n'
        '        }'
    )
    return _replace_once(source, original, patched, 'AudioPlayer.mm')


def _patch_font_atlas(source: str) -> str:
    # Xcode 26 / iOS 26 SDK defines iconv_t as a typed opaque pointer instead of void*.
    source = _replace_once(
        source,
        '    if (_iconv)\n    {\n        iconv_close(_iconv);\n        _iconv = nullptr;\n    }',
        '    if (_iconv && static_cast<iconv_t>(_iconv) != (iconv_t)-1)\n    {\n        iconv_close(static_cast<iconv_t>(_iconv));\n        _iconv = nullptr;\n    }',
        'CCFontAtlas.cpp (iconv_close)',
    )
    source = _replace_once(
        source,
        '        if (_iconv == (iconv_t)-1)',
        '        if (static_cast<iconv_t>(_iconv) == (iconv_t)-1)',
        'CCFontAtlas.cpp (iconv_t compare)',
    )
    source = _replace_once(
        source,
        '            iconv(_iconv, (char**)&pin, &inLen, &pout, &outLen);',
        '            iconv(static_cast<iconv_t>(_iconv), (char**)&pin, &inLen, &pout, &outLen);',
        'CCFontAtlas.cpp (iconv)',
    )
    return source


def _patch_apple_audio_headers(source: str, label: str) -> str:
    # Modern libc++ (Xcode 26 / Clang 21) no longer pulls <functional> transitively via <vector>/<mutex>.
    if '#include <functional>' in source:
        return source
    if source.count('#include <mutex>\n') != 1:
        raise RuntimeError(f'{label}: missing or ambiguous #include <mutex> context in Cocos2d-x 4.0')
    return source.replace('#include <mutex>\n', '#include <functional>\n#include <mutex>\n', 1)


def patch_cocos(cocos_dir: Path = COCOS):
    patches = (
        (cocos_dir / 'cmake/Modules/CocosConfigDepend.cmake', _patch_cocos_config_depend),
        (cocos_dir / 'cocos/audio/apple/AudioCache.h', lambda s: _patch_apple_audio_headers(s, 'AudioCache.h')),
        (cocos_dir / 'cocos/audio/apple/AudioPlayer.h', lambda s: _patch_apple_audio_headers(s, 'AudioPlayer.h')),
        (cocos_dir / 'cocos/audio/apple/AudioPlayer.mm', _patch_apple_audio_player),
        (cocos_dir / 'cocos/2d/CCFontAtlas.cpp', _patch_font_atlas),
    )
    for path, fn in patches:
        source = path.read_text(encoding='utf-8')
        patched = fn(source)
        if patched != source:
            path.write_text(patched, encoding='utf-8', newline='\n')


def native() -> Path:
    dependency('cocos.tar.gz', COCOS_URL, COCOS_SHA256, COCOS)
    dependency('external.zip', EXTERNAL_URL, EXTERNAL_SHA256, COCOS / 'external')
    patch_cocos(COCOS)

    xcode_dir = OUT / 'xcode'
    run(
        'cmake',
        '-G', 'Xcode',
        '-S', HERE,
        '-B', xcode_dir,
        '-DCMAKE_SYSTEM_NAME=iOS',
        '-DCMAKE_OSX_SYSROOT=iphoneos',
        '-DCMAKE_OSX_ARCHITECTURES=arm64',
        '-DCMAKE_XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET=13.0',
        '-DCMAKE_POLICY_VERSION_MINIMUM=3.5',
        f'-DCOCOS2DX_ROOT_PATH={COCOS.as_posix()}',
    )
    run(
        'xcodebuild',
        '-project', xcode_dir / 'SpireIOS.xcodeproj',
        '-scheme', 'Spire',
        '-configuration', 'Release',
        '-sdk', 'iphoneos',
        '-arch', 'arm64',
        'CODE_SIGNING_ALLOWED=NO',
        'CODE_SIGNING_REQUIRED=NO',
        'CODE_SIGN_IDENTITY=',
        'DEVELOPMENT_TEAM=',
        'ONLY_ACTIVE_ARCH=YES',
        'ENABLE_BITCODE=NO',
        'build',
    )

    candidates = [
        xcode_dir / 'Release-iphoneos/Spire.app',
        *xcode_dir.glob('**/Release-iphoneos/Spire.app'),
    ]
    built_app = next((p for p in candidates if (p / 'Spire').is_file()), None)
    if built_app is None:
        raise SystemExit(f'Built Spire.app not found under {xcode_dir}')

    lipo = subprocess.run(['lipo', '-info', str(built_app / 'Spire')], capture_output=True, text=True, check=True)
    if 'arm64' not in lipo.stdout:
        raise SystemExit(f'Unexpected iOS binary architecture: {lipo.stdout.strip()}')
    print(f'Verified native binary: {lipo.stdout.strip()}')
    return built_app


def generate_icons(app_dir: Path):
    """Synthesize opaque RGB iOS AppIcons from BigFatFish art on a deep-sea backdrop."""
    hero_path = ROOT / 'assets/characters/big_fat_fish/idle.png'
    base_size = 512
    canvas = Image.new('RGBA', (base_size, base_size), (7, 17, 31, 255))
    draw = ImageDraw.Draw(canvas)
    for i in range(base_size):
        t = i / (base_size - 1)
        r = int(7 + 8 * t)
        g = int(17 + 29 * t)
        b = int(31 + 52 * t)
        draw.line([(0, i), (base_size, i)], fill=(r, g, b, 255))
    # Subtle cyan frame glow inside the icon safe margin.
    draw.ellipse((46, 46, base_size - 46, base_size - 46), outline=(56, 226, 240, 120), width=6)

    if hero_path.is_file():
        with Image.open(hero_path).convert('RGBA') as hero:
            bbox = hero.getbbox()
            if bbox:
                hero = hero.crop(bbox)
            hero.thumbnail((420, 420), Image.Resampling.LANCZOS)
            x = (base_size - hero.width) // 2
            y = (base_size - hero.height) // 2 + 6
            canvas.alpha_composite(hero, (x, y))

    rgb = canvas.convert('RGB')
    for filename, size in ICON_SPECS:
        resized = rgb.resize((size, size), Image.Resampling.LANCZOS)
        resized.save(app_dir / filename, format='PNG', optimize=True)


def _transcode_bgm_to_m4a(src: Path, cache_dir: Path, keep_mp3: bool) -> tuple[Path, str]:
    if keep_mp3 or not shutil.which('afconvert'):
        return src, src.name
    dst = cache_dir / (src.stem + '.m4a')
    if not dst.exists() or dst.stat().st_mtime_ns < src.stat().st_mtime_ns:
        run('afconvert', '-f', 'm4af', '-d', 'aac', '-b', '128000', src, dst)
    return dst, dst.name


def _optimize_png(src: Path, dst: Path, max_size: tuple[int, int] | None, quantize: bool):
    if dst.exists() and dst.stat().st_mtime_ns >= max(src.stat().st_mtime_ns, Path(__file__).stat().st_mtime_ns):
        return
    dst.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(src) as image:
        out = image.convert('RGBA')
        if max_size is not None:
            out.thumbnail(max_size, Image.Resampling.LANCZOS)
        if quantize:
            out = out.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG)
        out.save(dst, format='PNG', optimize=True)


def stage_assets(app_dir: Path, cocos_dir: Path | None, keep_mp3: bool = False, quantize_png: bool = True):
    """Copy and size-optimize runtime assets into Spire.app for smooth SideStore sideloading."""
    assets = ROOT / 'assets'
    dirs = [assets / name for name in ('main-menu', 'cards', 'backgrounds', 'characters', 'enemies', 'relics', 'bgm', 'fonts', 'licenses')]
    dirs.extend(assets / 'runtime' / name for name in ('actors', 'vfx', 'icons', 'sfx'))

    png_cache = OUT / ('cache-png-q256' if quantize_png else 'cache-png-raw')
    bgm_cache = OUT / 'cache-bgm'
    png_cache.mkdir(parents=True, exist_ok=True)
    bgm_cache.mkdir(parents=True, exist_ok=True)

    # Quantize large sprite/vfx/card/background PNGs without altering pixel dimensions (except proportional card thumbs).
    quantize_folders = {'actors', 'vfx', 'cards', 'backgrounds', 'characters', 'enemies'}
    png_jobs: list[tuple[Path, Path, tuple[int, int] | None, bool]] = []
    copy_jobs: list[tuple[Path, Path]] = []

    for folder in dirs:
        if not folder.is_dir():
            continue
        for src in sorted(folder.rglob('*')):
            if not src.is_file() or src.suffix.lower() not in {'.png', '.jpg', '.wav', '.json', '.mp3', '.webp', '.ttf', '.txt', '.csv'}:
                continue
            rel = src.relative_to(folder.parent)
            if src.suffix.lower() == '.png' and (folder.name == 'cards' or (quantize_png and folder.name in quantize_folders)):
                cached = png_cache / rel
                max_size = (512, 768) if folder.name == 'cards' else None
                png_jobs.append((src, cached, max_size, quantize_png and folder.name in quantize_folders))
                copy_jobs.append((cached, app_dir / rel))
                continue
            if folder.name == 'bgm' and src.suffix.lower() == '.mp3':
                src, out_name = _transcode_bgm_to_m4a(src, bgm_cache, keep_mp3)
                rel = rel.with_name(out_name)

            copy_jobs.append((src, app_dir / rel))

    if png_jobs:
        workers = max(1, min(8, os.cpu_count() or 4))
        with ThreadPoolExecutor(max_workers=workers) as pool:
            futures = [pool.submit(_optimize_png, src, cached, max_size, q) for src, cached, max_size, q in png_jobs]
            for fut in futures:
                fut.result()

    for src, dst in copy_jobs:
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)

    if cocos_dir and (cocos_dir / 'licenses').is_dir():
        for notice in sorted((cocos_dir / 'licenses').rglob('*')):
            if notice.is_file():
                dst = app_dir / notice.relative_to(cocos_dir)
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(notice, dst)

    generate_icons(app_dir)

    # Keep Info.plist CFBundleDisplayName ASCII ("Spire") for Apple Developer Portal / SideStore appIdName,
    # while still displaying the Chinese title on Simplified Chinese iOS home screens.
    zh_lproj = app_dir / 'zh-Hans.lproj'
    zh_lproj.mkdir(parents=True, exist_ok=True)
    (zh_lproj / 'InfoPlist.strings').write_text(
        '"CFBundleDisplayName" = "深海机房";\n'
        '"NSLocalNetworkUsageDescription" = "用于在同一局域网或 Tailscale 虚拟局域网内建立双人联机对战房间。";\n',
        encoding='utf-8',
    )


def package_ipa(app_dir: Path, ipa_path: Path):
    """Create Payload/Spire.app ZIP with explicit POSIX permissions for SideStore/iOS."""
    if ipa_path.exists():
        ipa_path.unlink()
    executable = (app_dir / 'Spire').resolve()

    with ZipFile(ipa_path, 'w', compression=ZIP_DEFLATED, compresslevel=6) as ipa:
        for path in sorted(app_dir.rglob('*')):
            arcname = 'Payload/Spire.app/' + path.relative_to(app_dir).as_posix()
            if path.is_dir():
                info = ZipInfo(arcname + '/')
                info.external_attr = (stat.S_IFDIR | 0o755) << 16
                ipa.writestr(info, b'')
                continue
            is_exec = path.resolve() == executable or os.access(path, os.X_OK)
            mode = (stat.S_IFREG | (0o755 if is_exec else 0o644)) << 16
            info = ZipInfo(arcname)
            info.compress_type = ZIP_DEFLATED
            info.external_attr = mode
            ipa.writestr(info, path.read_bytes())


def verify_ipa(ipa_path: Path):
    """Validate IPA bundle structure, Info.plist, executable bit, fonts, audio, and icons."""
    with ZipFile(ipa_path, 'r') as ipa:
        names = set(ipa.namelist())
        prefix = 'Payload/Spire.app/'

        plist_name = prefix + 'Info.plist'
        if plist_name not in names:
            raise SystemExit('Missing Info.plist in IPA')
        plist = plistlib.loads(ipa.read(plist_name))

        exe_name = plist.get('CFBundleExecutable')
        if exe_name != 'Spire':
            raise SystemExit(f'Unexpected CFBundleExecutable: {exe_name!r}')
        for key in ('CFBundleDisplayName', 'CFBundleName'):
            val = plist.get(key, '')
            if not val or not str(val).isascii():
                raise SystemExit(f'{key} must be non-empty ASCII for SideStore/Apple appIdName: {val!r}')
        exe_entry = ipa.getinfo(prefix + exe_name)
        unix_mode = (exe_entry.external_attr >> 16) & 0o777
        if (unix_mode & 0o111) == 0:
            raise SystemExit(f'Executable bit missing on {exe_entry.filename} (mode={oct(unix_mode)})')

        if not plist.get('NSLocalNetworkUsageDescription'):
            raise SystemExit('Missing NSLocalNetworkUsageDescription in Info.plist')

        for font in plist.get('UIAppFonts', []):
            if prefix + font not in names:
                raise SystemExit(f'Bundled font declared in UIAppFonts missing: {font}')

        for icon_name, expected_size in ICON_SPECS:
            entry_name = prefix + icon_name
            if entry_name not in names:
                raise SystemExit(f'Missing AppIcon: {icon_name}')
            with Image.open(ipa.open(entry_name)) as icon:
                if icon.size != (expected_size, expected_size) or icon.mode != 'RGB':
                    raise SystemExit(f'Invalid AppIcon {icon_name}: size={icon.size}, mode={icon.mode}')

        sfx_manifest = prefix + 'sfx/manifest.json'
        if sfx_manifest not in names:
            raise SystemExit('Missing sfx/manifest.json in IPA')
        for cue in json.loads(ipa.read(sfx_manifest)):
            sfx_entry = prefix + 'sfx/' + cue['file']
            if sfx_entry not in names:
                raise SystemExit(f'Missing SFX cue file in IPA: {sfx_entry}')

        for stem in EXPECTED_BGM_STEMS:
            if (prefix + f'bgm/{stem}.m4a') not in names and (prefix + f'bgm/{stem}.mp3') not in names:
                raise SystemExit(f'Missing BGM track in IPA: bgm/{stem}.(m4a|mp3)')

        buckets: dict[str, int] = {}
        for info in ipa.infolist():
            if info.is_dir() or not info.filename.startswith(prefix):
                continue
            rel = info.filename[len(prefix):]
            top = rel.split('/', 1)[0] if '/' in rel else '(root)'
            buckets[top] = buckets.get(top, 0) + info.compress_size

    size_mb = ipa_path.stat().st_size / (1024 * 1024)
    print(f'Verified IPA: {ipa_path} ({size_mb:.2f} MB)')
    for key, comp_bytes in sorted(buckets.items(), key=lambda kv: kv[1], reverse=True)[:8]:
        print(f'  {key:14s} {comp_bytes / (1024 * 1024):6.2f} MB (compressed)')


def verify_local(cocos_override: Path | None, quantize_png: bool = True):
    """Non-macOS local smoke check: test Cocos patcher on copies + stage/verify a stub IPA."""
    cocos_src = cocos_override
    if cocos_src is None:
        for candidate in (COCOS, BUILD / 'android-deps/cocos'):
            if (candidate / 'cmake/Modules/CocosConfigDepend.cmake').is_file():
                cocos_src = candidate
                break
    if cocos_src is not None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_cocos = Path(tmp) / 'cocos'
            for rel in (
                'cmake/Modules/CocosConfigDepend.cmake',
                'cocos/audio/apple/AudioCache.h',
                'cocos/audio/apple/AudioPlayer.h',
                'cocos/audio/apple/AudioPlayer.mm',
                'cocos/2d/CCFontAtlas.cpp',
            ):
                dst = tmp_cocos / rel
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(cocos_src / rel, dst)
            patch_cocos(tmp_cocos)
            # Run a second time to verify idempotency.
            patch_cocos(tmp_cocos)
            print(f'Verified Cocos2d-x 4.0 iOS patches (idempotent) against {cocos_src}')
    else:
        print('Skipping Cocos patch check (no local Cocos2d-x 4.0 tree found).')

    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        stub_app = Path(tmp) / 'Spire.app'
        stub_app.mkdir()
        (stub_app / 'Spire').write_bytes(b'STUB_ARM64_BINARY')
        plist_text = (HERE / 'Info.plist').read_text(encoding='utf-8').replace('$(EXECUTABLE_NAME)', 'Spire')
        (stub_app / 'Info.plist').write_text(plist_text, encoding='utf-8')
        stage_assets(stub_app, cocos_src, keep_mp3=False, quantize_png=quantize_png)
        stub_ipa = Path(tmp) / 'Spire-dryrun.ipa'
        package_ipa(stub_app, stub_ipa)
        verify_ipa(stub_ipa)


def main():
    parser = argparse.ArgumentParser(description='Build unsigned arm64 iOS IPA for SideStore.')
    parser.add_argument('--keep-mp3', action='store_true', help='Keep original MP3 BGM instead of transcoding to 128kbps M4A.')
    parser.add_argument('--no-quantize', action='store_true', help='Keep 32-bit RGBA PNGs instead of 8-bit palette+alpha PNGs.')
    parser.add_argument('--verify-local', action='store_true', help='Run local patch + asset staging + stub IPA checks without Xcode.')
    parser.add_argument('--cocos-dir', type=Path, default=None, help='Optional existing Cocos2d-x 4.0 directory for --verify-local.')
    args = parser.parse_args()

    if args.verify_local:
        verify_local(args.cocos_dir, quantize_png=not args.no_quantize)
        return

    if sys.platform != 'darwin':
        raise SystemExit('Full iOS IPA builds require macOS + Xcode (e.g. GitHub Actions macos-latest). '
                         'Use --verify-local on Windows/Linux to check patches and asset staging.')

    OUT.mkdir(parents=True, exist_ok=True)
    DEPS.mkdir(parents=True, exist_ok=True)
    built_app = native()

    staged_app = OUT / 'Spire.app'
    if staged_app.exists():
        shutil.rmtree(staged_app)
    shutil.copytree(built_app, staged_app, symlinks=True)

    stage_assets(staged_app, COCOS, keep_mp3=args.keep_mp3, quantize_png=not args.no_quantize)
    ipa_path = OUT / 'Spire.ipa'
    package_ipa(staged_app, ipa_path)
    verify_ipa(ipa_path)


if __name__ == '__main__':
    main()
