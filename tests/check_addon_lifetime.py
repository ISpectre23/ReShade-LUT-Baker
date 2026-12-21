"""Check the real x64 module's loader contract without a game."""

import ctypes
import pathlib
import sys


def main():
    path = pathlib.Path(sys.argv[1]).resolve()
    # The static CRT needs thread attach and detach notifications.
    if b"DisableThreadLibraryCalls\0" in path.read_bytes():
        raise RuntimeError("The add-on imports DisableThreadLibraryCalls with the static CRT.")

    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.FreeLibrary.argtypes = [ctypes.c_void_p]
    kernel.FreeLibrary.restype = ctypes.c_int
    for _ in range(3):
        module = ctypes.CDLL(str(path))
        try:
            # Loading must not require a live ReShade manager under the loader lock.
            init = module.AddonInit
            init.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
            init.restype = ctypes.c_bool
            if init(module._handle, kernel._handle):
                raise RuntimeError("Unexpected registration without a ReShade host.")
            getattr(module, "AddonUninit")
        finally:
            if not kernel.FreeLibrary(module._handle):
                raise ctypes.WinError(ctypes.get_last_error())


if __name__ == "__main__":
    main()
