#!/bin/sh
# Runs INSIDE the mstorsjo/llvm-mingw container (release.sh starts it).
#   /src  repo (read-only)     /out  windows/dist (read-write)
# Builds engine + TIP + app for x86, x64, ARM64, then links the ARM64X pure-forwarder
# VietTelexTIP.dll with lld-link. Results: /out/bin/<arch>/.
set -eu
VERSION="$1"
PUBLISHER="${2:-}"   # pinned update signer (app/src/updater.cpp); empty = updater fails closed
W=/src/windows
# Release TIP DLLs carry the version in their NAME (VietTelexTIP_1_0_6.dll): an upgrade
# then installs a NEW file instead of overwriting the one loaded in running apps, and the
# registry points at it at once — no reboot. Underscores, not dots (forwarder module refs).
V="_$(echo "$VERSION" | tr . _)"
for pair in i686:x86 x86_64:x64 aarch64:arm64; do
  triple="${pair%%:*}-w64-mingw32"; arch="${pair##*:}"
  b="/tmp/build-$arch"
  cmake -S "$W" -B "$b" -G Ninja -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_C_COMPILER="$triple-clang" -DCMAKE_CXX_COMPILER="$triple-clang++" \
    -DCMAKE_RC_COMPILER="$triple-windres" -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DVTX_BUILD_TESTS=OFF -DVTX_IME_TESTS=OFF -DVTX_VERSION="$VERSION" \
    -DVTX_EXPECTED_PUBLISHER="$PUBLISHER" >/dev/null
  cmake --build "$b" > "$b.log" 2>&1 || { tail -40 "$b.log"; exit 1; }
  if grep -E "warning:" "$b.log" | grep -v character-conversion | grep -q .; then
    grep -E "warning:" "$b.log" | grep -v character-conversion | sort -u >&2
  fi
  # Size budget (2026-10: ~500 KB TIP sau sửa MISA #134 / ~145 KB helper at most per arch; 2026-11 1.3.18:
  # ~537 KB x86 sau gợi ý âm lịch/Tết, debug log có header, Notepad Edit — +30 KB đúng tính năng; 2026-12 1.3.47:
  # 560 -> 570 KB, x86 ~562 KB sau nhớ trễ kho web theo app (WebStoreLag) và ô Excel #206 — mang từ sang ô sửa,
  # thời điểm hook bắt đầu gõ; 2026-12: 570 -> 500 KB và helper 180 -> 115 KB, x86 đo được 476 KB / 94 KB sau khi
  # bỏ bản printf/strtod của mingw (ime/src/no_mingw_stdio.cpp, ~50 KB mỗi tệp) và 12 biểu tượng chữ trong TIP
  # (ime/res/glyph_placeholder.ico, ~32 KB)). The TIP is loaded
  # into every process; a jump means libc++abi's demangler (ime/src/no_demangle.cpp), mingw's
  # own printf / strtod (ime/src/no_mingw_stdio.cpp) or
  # dead code (-ffunction-sections / --gc-sections / ThinLTO, CMakeLists.txt) came back.
  for f in "$b/ime/VietTelexTIP.dll:500000" "$b/app/VietTelexSetupHelper.exe:115000"; do
    sz=$(wc -c < "${f%%:*}")
    [ "$sz" -le "${f##*:}" ] || { echo "${f%%:*}: $sz bytes > budget ${f##*:}" >&2; exit 1; }
  done
  # Size report (CI log): the numbers a change is compared against.
  for f in "$b/ime/VietTelexTIP.dll" "$b/app/VietTelex.exe" "$b/app/VietTelexUia.exe" "$b/app/VietTelexSetupHelper.exe"; do
    echo "  size $arch $(basename "$f") $(wc -c < "$f") bytes"
  done
  mkdir -p "/out/bin/$arch"
  cp "$b/app/VietTelex.exe" "$b/app/VietTelexUia.exe" "$b/app/VietTelexSetupHelper.exe" "/out/bin/$arch/"
  cp "$b/ime/VietTelexTIP.dll" "/out/bin/$arch/VietTelexTIP$V.dll"
  echo "  built $arch"
done

# ---- ARM64X pure forwarder (Microsoft "Arm64X pure forwarder DLL" recipe, lld flavour)
a=/out/bin/arm64
mv "$a/VietTelexTIP$V.dll" "$a/VietTelexTIP_arm64$V.dll"
cp "/out/bin/x64/VietTelexTIP$V.dll" "$a/VietTelexTIP_x64$V.dll"
f=/tmp/fwd; mkdir -p "$f"
# Forwarder .def files naming this release's halves.
sed "s/VietTelexTIP_arm64\./VietTelexTIP_arm64$V./g" "$W/ime/src/arm64x/arm64_exports.def" > "$f/arm64.def"
sed "s/VietTelexTIP_x64\./VietTelexTIP_x64$V./g" "$W/ime/src/arm64x/x64_exports.def" > "$f/x64.def"
clang --target=aarch64-pc-windows-msvc -x c -c "$W/ime/src/arm64x/empty.cpp" -o "$f/native.obj"
clang --target=arm64ec-pc-windows-msvc -x c -c "$W/ime/src/arm64x/empty.cpp" -o "$f/ec.obj"
# Version/icon resource so the forwarder looks like the product it is.
aarch64-w64-mingw32-windres -I"$W/ime/src" -DVTX_VER_MAJOR="$(echo "$VERSION" | cut -d. -f1)" \
  -DVTX_VER_MINOR="$(echo "$VERSION" | cut -d. -f2)" -DVTX_VER_PATCH="$(echo "$VERSION" | cut -d. -f3)" \
  -DVTX_VER_BUILD=0 -O res "$W/ime/src/VietTelexTIP.rc" "$f/fwd.res"
# _load_config_used comes from the ARM64X-aware mingw-w64 CRT: without a load config
# the loader cannot see the EC (x64) view at all.
L=/opt/llvm-mingw/aarch64-w64-mingw32/lib
lld-link /nologo /dll /noentry /machine:arm64x \
  "/defarm64native:$f/arm64.def" "/def:$f/x64.def" \
  "$f/native.obj" "$f/ec.obj" "$f/fwd.res" "$L/libmingwex.a" "$L/libmingw32.a" /include:_load_config_used \
  "/out:$a/VietTelexTIP$V.dll"
# Prove both views: ARM64X format, native exports -> _arm64, EC exports -> _x64.
info="$(llvm-readobj --file-headers --coff-exports --coff-load-config "$a/VietTelexTIP$V.dll")"
echo "$info" | grep -q "Format: COFF-ARM64X" || { echo "forwarder is not ARM64X" >&2; exit 1; }
echo "$info" | grep -q "ForwardedTo: VietTelexTIP_arm64$V.DllGetClassObject" || { echo "no native forward" >&2; exit 1; }
echo "$info" | grep -q "ForwardedTo: VietTelexTIP_x64$V.DllGetClassObject" || { echo "no EC forward" >&2; exit 1; }
echo "$info" | grep -q "CHPEMetadataPointer: 0x[1-9A-Fa-f]" || { echo "no CHPE metadata" >&2; exit 1; }
echo "  built ARM64X forwarder VietTelexTIP$V.dll (native -> VietTelexTIP_arm64$V.dll, x64 -> VietTelexTIP_x64$V.dll)"
