"""Check the actual x64 ZIP without registration, UAC, hooks or user data."""
from pathlib import Path
import ctypes as ct
import hashlib
import subprocess
import sys
import shutil
import uuid
import zipfile


def check(condition, message):
    if not condition:
        raise RuntimeError(message)


def check_tsf(path):
    dll = ct.WinDLL(str(path))
    handle = dll._handle
    for name in ('DllGetClassObject', 'DllRegisterServer', 'DllUnregisterServer', 'DllCanUnloadNow'):
        getattr(dll, name)
    factory = dll.DllGetClassObject
    factory.argtypes = [ct.c_void_p, ct.c_void_p, ct.POINTER(ct.c_void_p)]
    factory.restype = ct.c_uint32
    iid = uuid.UUID('00000001-0000-0000-C000-000000000046').bytes_le
    value = ct.c_void_p()
    old = uuid.UUID('A3F4CDED-B1E9-41EE-9CA6-7B4D0DE6CB0A').bytes_le
    own = uuid.UUID('D7B1C618-9F3E-4E7B-B96E-5C13D1A5B4C2').bytes_le
    check(factory(old, iid, ct.byref(value)) == 0x80040111 and not value.value, 'claims official CLSID')
    check(factory(own, iid, ct.byref(value)) == 0 and value.value, 'missing Fluent class factory')
    vtable = ct.cast(value, ct.POINTER(ct.POINTER(ct.c_void_p))).contents
    release = ct.WINFUNCTYPE(ct.c_ulong, ct.c_void_p)(vtable[2])
    check(release(value) == 0 and dll.DllCanUnloadNow() == 0, 'COM reference leaked')
    del factory, dll
    ct.windll.kernel32.FreeLibrary(ct.c_void_p(handle))


def main():
    archive = Path(sys.argv[1]).resolve()
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    check(digest == Path(str(archive) + '.sha256').read_text().split()[0], 'SHA256 mismatch')
    base = archive.parent / ('测试 release ' + uuid.uuid4().hex)
    base.mkdir()
    try:
        with zipfile.ZipFile(archive) as z:
            for entry in z.namelist():
                parts = entry.replace('\\', '/').lower().split('/')
                for part in parts:
                    check(part not in {'user_dicts', 'sync', 'backup', 'installation.yaml',
                                       'user.yaml', 'custom_phrase.txt', 'config.json'} and
                          not part.endswith(('.userdb', '.custom.yaml', '.log')), entry)
            z.extractall(base)
        for name in ('install_and_run', 'uninstall_restore', 'stop', 'settings'):
            bat = (base / (name + '.bat')).read_bytes()
            check(bat.startswith(b'@echo off\r\n') and b'%~dp0service.ps1' in bat, name)
        check_tsf(base / 'weasel-fluent-tsf.dll')
        args = ['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass',
                '-File', str(base / 'service.ps1'), '-Action', 'Check']
        subprocess.run(args, check=True, timeout=20)
        (base / 'weasel-fluent-tsf.dll').rename(base / 'disabled.dll')
        result = subprocess.run(args, capture_output=True, timeout=20)
        check(result.returncode and b'weasel-fluent-tsf.dll' in result.stderr, 'missing DLL went unnoticed')
        print('PASS: checksum, clean ZIP, launchers, TSF ownership, missing DLL')
    finally:
        if base.resolve().parent == archive.parent and not base.is_symlink():
            shutil.rmtree(base)


if __name__ == '__main__':
    main()
