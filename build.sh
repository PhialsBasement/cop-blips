#!/bin/sh
# Cross-builds cop-blips.asi with clang-cl against ViceHook 0.6.1's SDK, without
# the C runtime: its startup, stdio and console code import kernel32 functions
# PengVIn's census refuses. The plugin then imports only kernel32 and ViceHook.dll.
set -eu
cd "$(dirname "$0")"
X=${XWIN:-$HOME/.cache/cargo-xwin/xwin}
SDK=${VICEHOOK_SDK:?set VICEHOOK_SDK to the SDK folder of ViceHook 0.6.1}
FLAGS="--target=x86_64-pc-windows-msvc /nologo /std:c++17 /O2 /W3 /GR- /EHs-c- /GS- /Gs1000000 /Zl
  -D_HAS_EXCEPTIONS=0 -DWIN32_LEAN_AND_MEAN -DNOMINMAX
  /imsvc $X/crt/include /imsvc $X/sdk/include/ucrt /imsvc $X/sdk/include/um /imsvc $X/sdk/include/shared /I $SDK/inc"
clang-cl $FLAGS /c cop_blips.cpp /Fo:cop_blips.obj
clang-cl $FLAGS /c crt.cpp /Fo:crt.obj
lld-link /nologo /DLL /NODEFAULTLIB /ENTRY:DllMain /OUT:cop-blips.asi cop_blips.obj crt.obj \
  "$SDK/lib/ViceHook.lib" /LIBPATH:"$X/sdk/lib/um/x86_64" kernel32.lib
# PengVIn refuses a DLL whose base-relocation table is empty.
llvm-readobj --coff-basereloc cop-blips.asi | grep -q DIR64 || { echo "cop-blips.asi has no base relocations: PengVIn would refuse it" >&2; exit 1; }
echo built cop-blips.asi
