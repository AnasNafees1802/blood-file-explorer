#!/usr/bin/env bash
# Builds "Blood File Explorer.exe" for Windows from Ubuntu (WSL). Blood writes LLVM IR, Clang
# compiles that and the small Windows layer in native/, and lld-link joins them using the Windows
# SDK already on this computer. Nothing is downloaded.
#
# Usage: ./build.sh [OUT.exe]        Needs: blood 0.0.23, clang 18, lld, python3, the Windows SDK
#                                    and the Visual Studio 2022 C++ libraries.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; out="$(realpath -m "${1:-$here/Blood File Explorer.exe}")"
[ -f ~/clang18/env.sh ] && . ~/clang18/env.sh
cache=~/.cache/blood-file-explorer; mkdir -p "$cache/obj" "$cache/lib"
kits="/mnt/c/Program Files (x86)/Windows Kits/10"
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
libs="kernel32 synchronization bcrypt ws2_32 user32 gdi32 dwmapi ole32 oleaut32 uuid shell32 shlwapi rstrtmgr windowscodecs advapi32 legacy_stdio_definitions libcmt libvcruntime ucrt"

# One local copy of the SDK's headers, in lower case because Linux minds the difference, and of
# the libraries. Reading them across /mnt/c each time would be slow.
if [ ! -f "$cache/sdk/ok" ]; then
  inc="$(ls -d "$kits"/Include/10.* | tail -1)"; mkdir -p "$cache/sdk"
  (cd "$inc"; tar cf - --exclude='*.idl' --exclude='*.c' um shared ucrt) | tar xf - --no-same-permissions -C "$cache/sdk"
  chmod -R u+rwX "$cache/sdk"
  python3 - "$cache/sdk" <<'PY'
import os, re, sys
for d, _, files in os.walk(sys.argv[1]):
    for f in files:
        p = os.path.join(d, f); b = open(p, "rb").read(); os.remove(p)
        b = re.sub(rb'(#\s*include\s*[<"])([^>"]+)', lambda m: m[1] + m[2].lower().replace(b"\\", b"/"), b)
        open(os.path.join(d, f.lower()), "wb").write(b)
PY
  touch "$cache/sdk/ok"
fi
have="$cache/lib/ok-$(echo "$libs" | md5sum | cut -c1-8)"
if [ ! -f "$have" ]; then
  msvc="$(ls -d /mnt/c/Program\ Files/Microsoft\ Visual\ Studio/2022/*/VC/Tools/MSVC/*/lib/{x64,onecore/x64} 2>/dev/null | head -1 || true)"
  sdk="$(ls -d "$kits"/Lib/10.* | tail -1)"
  for l in $libs oldnames legacy_stdio_wide_specifiers onecore onecoreuap; do for d in "$msvc" "$sdk/um/x64" "$sdk/ucrt/x64"; do
    f="$(ls "$d" | grep -ix "$l.lib" || true)"; if [ -n "$f" ]; then cp -f "$d/$f" "$cache/lib/$l.lib"; fi; done; done
  touch "$have"
fi

cd "$here"
blood build bfe.main.main --emit ir --target windows-x64 -o "$work/ir" >/dev/null
s="$cache/sdk"
for f in window shell; do
  clang --target=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -O2 -Wall -Wno-unknown-pragmas -Wno-pragma-pack -Wno-microsoft \
    -Wno-ignored-attributes -Wno-missing-braces -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000008 -D_MT -D_DLL -isystem native/compat \
    -isystem "$s/ucrt" -isystem "$s/um" -isystem "$s/shared" -c native/$f.c -o "$work/$f.obj" &
done
python3 tools/resources.py native "$work/app.res"
wait
# The Visual C++ part is linked in, because a new Windows does not have VCRUNTIME140.dll.
cd "$work/ir"; flags="$(sed -n 's/^cflags: //p' MANIFEST.txt)"; export flags cache
# Pieces that did not change are not compiled again.
ls *.ll | xargs -P "$(nproc)" -I{} bash -c 'h=$cache/obj/$( (echo "$flags"; cat {}) | md5sum | cut -c1-32); [ -f $h ] || { clang -c $flags {} -o $h.$$ && mv $h.$$ $h; }; cp $h {}.obj'
lld-link /nologo "/out:$work/out.exe" /subsystem:windows /entry:mainCRTStartup /nodefaultlib:libucrt /nodefaultlib:msvcrt /nodefaultlib:vcruntime /stack:8388608 /opt:ref /opt:safeicf /debug:none \
  "/libpath:$cache/lib" *.obj "$work/window.obj" "$work/shell.obj" "$work/app.res" $(printf '%s.lib ' $libs)
cp "$work/out.exe" "$out"; ls -la "$out"
