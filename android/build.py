"""Build the standalone arm64 test APK. Never starts adb or deploys to a device."""
from hashlib import file_digest
import json
import os
from pathlib import Path
import shutil
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BUILD = ROOT / 'build'
OUT = BUILD / 'android'
DEPS = BUILD / 'android-deps'
COCOS = DEPS / 'cocos'
TOOLS = BUILD / 'android-tools'
SDK = Path(os.getenv('ANDROID_HOME') or os.getenv('ANDROID_SDK_ROOT') or TOOLS / 'sdk')
NDK = Path(os.getenv('ANDROID_NDK_HOME') or (TOOLS / 'android-ndk-r27d' if (TOOLS / 'android-ndk-r27d').is_dir()
                                           else SDK / 'ndk/27.3.13750724'))
BT = SDK / 'build-tools/35.0.0'
ANDROID_JAR = SDK / 'platforms/android-35/android.jar'
ABI = 'arm64-v8a'


def run(*args):
    subprocess.run(args, check=True, cwd=OUT)


def dependency(name, url, digest, destination):
    """Same immutable archives as the desktop xmake package, separate build tree."""
    archive = DEPS / name
    stamp = DEPS / (name + '.sha256')
    if stamp.exists() and stamp.read_text() == digest and (destination / 'CMakeLists.txt').exists():
        return
    if not archive.exists():
        partial = DEPS / (name + '.part')
        run('curl', '-fL', url, '-o', partial)
        partial.replace(archive)
    with archive.open('rb') as stream:
        if file_digest(stream, 'sha256').hexdigest() != digest:
            raise SystemExit(f'Checksum mismatch: {archive}')
    destination.mkdir(exist_ok=True, parents=True)
    # Skip Linux-only symlinks, which cannot be extracted on a standard Windows account.
    run('tar', '-xf', archive, '-C', destination, '--strip-components', '1', '--exclude=*/linux-specific/*')
    stamp.write_text(digest)


def _patch_url_audio_player(source: str) -> str:
    volume = '''    int dbVolume = 2000 * log10(volume);
    if (dbVolume < SL_MILLIBEL_MIN)
    {
        dbVolume = SL_MILLIBEL_MIN;
    }'''
    safe_volume = '''    int dbVolume = SL_MILLIBEL_MIN;
    if (volume > 0.0f)
    {
        const float level = 2000.0f * log10f(volume);
        dbVolume = static_cast<int>(std::max(static_cast<float>(SL_MILLIBEL_MIN), std::min(0.0f, level)));
    }'''
    destructor = '''    __playerContainerMutex.unlock();
}

void UrlAudioPlayer::playEventCallback(SLPlayItf caller, SLuint32 playEvent)'''
    # Unregister and release the callback lock before destroying the OpenSL object.
    cleanup = destructor.replace('unlock();', 'unlock();\n    destroy();')
    for name, original, patched in (('setVolumeToSLPlayer', volume, safe_volume),
                                    ('~UrlAudioPlayer', destructor, cleanup)):
        if source.count(original) + source.count(patched) != 1:
            raise RuntimeError(f'UrlAudioPlayer.cpp: missing or ambiguous {name} patch context in Cocos2d-x 4.0')
        source = source.replace(original, patched)
    return source


def patch_cocos():
    path = COCOS / 'cocos/audio/android/UrlAudioPlayer.cpp'
    source = path.read_text(encoding='utf-8')
    patched = _patch_url_audio_player(source)
    if patched != source:
        path.write_text(patched, encoding='utf-8', newline='\n')


def native():
    dependency('cocos.tar.gz', 'https://codeload.github.com/cocos2d/cocos2d-x/tar.gz/refs/tags/cocos2d-x-4.0',
               'b6e5a6d7036fec2c7031c10ba7d56901eef018a20b406a84f09a28435655c332', COCOS)
    dependency('external.zip', 'https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/archive/refs/tags/metal-support-22.zip',
               '721c0588f10c7e445d4b4103efcf3869203fffa9bf7836deb3c6bb51b2f8a764', COCOS / 'external')
    patch_cocos()
    run('cmake', '-G', 'Ninja', '-S', HERE, '-B', 'native', '-DCMAKE_BUILD_TYPE=Release',
        f'-DCMAKE_TOOLCHAIN_FILE={NDK.as_posix()}/build/cmake/android.toolchain.cmake',
        f'-DANDROID_ABI={ABI}', '-DANDROID_PLATFORM=android-24', '-DANDROID_STL=c++_static',
        '-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON', '-DCMAKE_POLICY_VERSION_MINIMUM=3.5')
    run('cmake', '--build', 'native', '--target', 'spire')
    strip = next((NDK / 'toolchains/llvm/prebuilt').glob('*/bin/llvm-strip.exe'))
    run(strip, '--strip-unneeded', 'native/libspire.so', '-o', 'libspire.so')


def dex():
    java = COCOS / 'cocos/platform/android/java'
    jars = sorted((java / 'libs').glob('*.jar'))
    for folder in ('classes', 'generated'):
        path = OUT / folder
        if path.exists():
            shutil.rmtree(path)
        path.mkdir()
    for aidl in (java / 'src').rglob('*.aidl'):
        # Pass relative paths so aidl.exe never embeds localized/non-UTF-8 ancestor paths in generated comments.
        run(BT / 'aidl.exe', '-I', os.path.relpath(java / 'src', OUT), '-o', 'generated', os.path.relpath(aidl, OUT))
    sources = [HERE / 'SpireActivity.java', *(java / 'src').rglob('*.java'), *(OUT / 'generated').rglob('*.java')]
    run('javac', '-encoding', 'UTF-8', '-source', '8', '-target', '8', '-bootclasspath',
        os.pathsep.join(map(str, [ANDROID_JAR, BT / 'core-lambda-stubs.jar'])),
        '-classpath', os.pathsep.join(map(str, jars)), '-d', 'classes', *sources)
    run('jar', 'cf', 'classes.jar', '-C', 'classes', '.')
    run('java', '-cp', BT / 'lib/d8.jar', 'com.android.tools.r8.D8', '--min-api', '24',
        '--lib', ANDROID_JAR, '--output', '.', 'classes.jar', *jars)


def write_assets(apk):
    assets = ROOT / 'assets'
    dirs = [assets / name for name in ('main-menu', 'cards', 'backgrounds', 'characters', 'enemies', 'relics', 'bgm', 'fonts', 'licenses')]
    dirs.extend(assets / 'runtime' / name for name in ('actors', 'vfx', 'icons', 'sfx'))
    cache = OUT / 'cards'
    cache.mkdir(exist_ok=True)
    for folder in dirs:
        for src in sorted(folder.rglob('*')):
            if not src.is_file() or src.suffix not in {'.png', '.jpg', '.wav', '.json', '.mp3', '.webp', '.ttf', '.txt', '.csv'}:
                continue
            name = 'assets/' + src.relative_to(folder.parent).as_posix()
            # Card crops are proportional. Frame atlases and character hit boxes use absolute pixels.
            if folder.name == 'cards' and src.suffix == '.png':
                small = cache / src.name
                if not small.exists() or small.stat().st_mtime_ns < max(src.stat().st_mtime_ns, Path(__file__).stat().st_mtime_ns):
                    with Image.open(src) as image:
                        image.thumbnail((512, 768), Image.Resampling.LANCZOS)
                        image.save(small)
                src = small
            # Cocos/OpenSL needs a seekable AssetFileDescriptor for audio.
            apk.write(src, name, ZIP_DEFLATED if src.suffix in {'.json', '.ttf'} else ZIP_STORED)
    for notice in (COCOS / 'licenses').rglob('*'):
        if notice.is_file():
            apk.write(notice, 'assets/' + notice.relative_to(COCOS).as_posix(), ZIP_DEFLATED)


def package():
    run(BT / 'aapt2.exe', 'link', '-I', ANDROID_JAR, '--manifest', HERE / 'AndroidManifest.xml', '-o', 'base.apk')
    with ZipFile(OUT / 'base.apk', 'a') as apk:
        apk.write(OUT / 'classes.dex', 'classes.dex', ZIP_DEFLATED)
        apk.write(OUT / 'libspire.so', f'lib/{ABI}/libspire.so', ZIP_STORED)
        write_assets(apk)
    run(BT / 'zipalign.exe', '-f', '-P', '16', '4', 'base.apk', 'aligned.apk')
    if not (OUT / 'debug.keystore').exists():
        run('keytool', '-genkeypair', '-keystore', 'debug.keystore', '-storepass', 'android', '-keypass', 'android',
            '-alias', 'androiddebugkey', '-keyalg', 'RSA', '-validity', '10000', '-dname', 'CN=Android Debug')
    signer = ['java', '-jar', BT / 'lib/apksigner.jar']
    run(*signer, 'sign', '--ks', 'debug.keystore', '--ks-pass', 'pass:android', '--out', 'spire.apk', 'aligned.apk')
    run(*signer, 'verify', '--verbose', 'spire.apk')
    run(BT / 'zipalign.exe', '-c', '-P', '16', '4', 'spire.apk')
    with ZipFile(OUT / 'spire.apk') as apk:
        for cue in json.loads(apk.read('assets/sfx/manifest.json')):
            entry = apk.getinfo('assets/sfx/' + cue['file'])
            if entry.compress_type != ZIP_STORED:
                raise SystemExit(f'Audio must be seekable: {entry.filename}')
        for entry in apk.infolist():
            if entry.filename.startswith('assets/bgm/') and entry.compress_type != ZIP_STORED:
                raise SystemExit(f'BGM must be seekable: {entry.filename}')
    print(OUT / 'spire.apk')


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    DEPS.mkdir(parents=True, exist_ok=True)
    if os.getenv('JAVA_HOME'):
        os.environ['PATH'] = str(Path(os.environ['JAVA_HOME']) / 'bin') + os.pathsep + os.environ['PATH']
    elif not shutil.which('javac'):
        jdks = sorted((Path.home() / '.jdks').glob('jdk-*/bin/javac.exe'))
        if jdks:
            os.environ['PATH'] += os.pathsep + str(jdks[-1].parent)
    if not shutil.which('cmake') or not shutil.which('ninja'):
        vs = Path(os.environ['ProgramFiles']) / 'Microsoft Visual Studio'
        bundles = sorted(vs.glob('*/*/Common7/IDE/CommonExtensions/Microsoft/CMake'))
        if bundles:
            for folder in ('CMake/bin', 'Ninja'):
                os.environ['PATH'] += os.pathsep + str(bundles[-1] / folder)
    for path in (ANDROID_JAR, BT / 'aapt2.exe', NDK / 'build/cmake/android.toolchain.cmake'):
        if not path.is_file():
            raise SystemExit(f'Missing {path}. See README Android prerequisites.')
    native()
    dex()
    package()
