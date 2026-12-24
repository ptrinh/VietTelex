#!/bin/sh
# ime/src/no_mingw_stdio.cpp replaces mingw-w64's printf / strtod with the C runtime's, which
# cannot format or parse an 80-bit long double. Nothing in the Windows binaries may use one.
#   $1 = windows/ source directory
set -eu
W="$1"
hits=$(grep -rnE 'long[[:space:]]+double|std::stold|strtold|wcstold|%[-+ #0-9.*]*L[fFeEgGaA]' \
         "$W/ime/core" "$W/ime/src" "$W/app/core" "$W/app/src" "$W/engine/src" "$W/engine/include" \
       | grep -v 'ime/src/no_mingw_stdio.cpp' || true)
if [ -n "$hits" ]; then
  echo "long double in code linked into the Windows binaries (see ime/src/no_mingw_stdio.cpp):" >&2
  echo "$hits" >&2
  exit 1
fi
# The check itself must be able to fail.
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
printf 'long double x = 1.0L;\n' > "$t/a.cpp"
grep -qE 'long[[:space:]]+double' "$t/a.cpp" || { echo "self-check failed" >&2; exit 1; }
echo "no long double in the Windows sources"
