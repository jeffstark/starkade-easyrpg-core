#!/bin/bash
# Builds EasyRPG Player (GPL-3; RPG Maker 2000/2003) for iOS arm64 as one libretro dylib, with every dependency linked
# in statically. Run from build-cores.sh ("easyrpg"), which fetches the pinned sources and wraps the result.
# Dependencies (all allow commercial redistribution): liblcf (MIT), libpng (libpng license), pixman (MIT), expat (MIT),
# fmt (MIT), inih (BSD), libogg + libvorbis (BSD), speexdsp (BSD), libmpg123 (LGPL-2.1), zlib and ICU from the SDK.
# Audio: WAV (built-in dr_wav), MIDI (built-in FmMidi synth), Ogg Vorbis, MP3. Left out: libsndfile, Opus, WildMidi,
# FluidSynth/FluidLite, libxmp (MOD), FreeType/HarfBuzz (TrueType fonts; the built-in bitmap fonts are used), lhasa.
set -eu
ROOT="$(cd "$(dirname "$0")" && pwd)"
S="$ROOT/src"; P="$S/easyrpg-deps"   # P: install prefix for the static dependencies
SDK=$(xcrun --sdk iphoneos --show-sdk-path); MIN=17.0; J=$(sysctl -n hw.ncpu)
CF="-arch arm64 -isysroot $SDK -miphoneos-version-min=$MIN -O2"
rm -rf "$P"; mkdir -p "$P/include" "$P/lib"

IOS=(-G Ninja -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_SYSTEM_PROCESSOR=arm64 -DCMAKE_OSX_ARCHITECTURES=arm64
  -DCMAKE_OSX_DEPLOYMENT_TARGET=$MIN -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
  -DCMAKE_INSTALL_PREFIX="$P" -DCMAKE_PREFIX_PATH="$P" -DCMAKE_FIND_ROOT_PATH="$P")
# cmake dependency: dir [cmake args]
cmk() { local d="$1"; shift; rm -rf "$d/build-ios"
  cmake -S "$d" -B "$d/build-ios" "${IOS[@]}" -DBUILD_SHARED_LIBS=OFF "$@" && cmake --build "$d/build-ios" -j"$J" --target install; }
# hand-built static library (projects with no CMake build): name cflags files...
arc() { local n="$1" f="$2"; shift 2; local o="$S/easyrpg-deps/obj-$n"; mkdir -p "$o"
  for c in "$@"; do xcrun clang $CF $f -c "$c" -o "$o/$(basename "$c").o"; done
  ar rcs "$P/lib/lib$n.a" "$o"/*.o; rm -rf "$o"; }

cmk "$S/libpng" -DPNG_SHARED=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF -DPNG_FRAMEWORK=OFF
cmk "$S/libexpat/expat" -DEXPAT_BUILD_TOOLS=OFF -DEXPAT_BUILD_EXAMPLES=OFF -DEXPAT_BUILD_TESTS=OFF -DEXPAT_BUILD_DOCS=OFF -DEXPAT_SHARED_LIBS=OFF
cmk "$S/fmt" -DFMT_TEST=OFF -DFMT_DOC=OFF
cmk "$S/ogg" -DINSTALL_DOCS=OFF -DBUILD_TESTING=OFF
cmk "$S/vorbis"

# mpg123 has no git repository; its release tarball, checked against a pinned hash.
M="$S/mpg123-1.33.4"
if [ ! -d "$M" ]; then
  curl -sfL -o "$S/mpg123.tar.bz2" https://www.mpg123.de/download/mpg123-1.33.4.tar.bz2
  echo "3ae8c9ff80a97bfc0e22e89fbcd74687eca4fc1db315b12607f27f01cb5a47d9  $S/mpg123.tar.bz2" | shasum -a 256 -c
  tar -xjf "$S/mpg123.tar.bz2" -C "$S"; rm "$S/mpg123.tar.bz2"
fi
cmk "$M/ports/cmake" -DBUILD_PROGRAMS=OFF -DBUILD_LIBOUT123=OFF -DNETWORK=OFF

# pixman (meson only): its portable C code, as EasyRPG's own iOS build does (no NEON).
X="$S/pixman/pixman"
sed -e 's/@PIXMAN_VERSION_MAJOR@/0/; s/@PIXMAN_VERSION_MINOR@/46/; s/@PIXMAN_VERSION_MICRO@/4/' "$X/pixman-version.h.in" > "$X/pixman-version.h"
printf '%s\n' '#define PACKAGE "pixman"' '#define SIZEOF_LONG 8' '#define HAVE_PTHREADS 1' '#define TLS __thread' \
  '#define HAVE_POSIX_MEMALIGN 1' '#define HAVE_GETPAGESIZE 1' '#define HAVE_MMAP 1' '#define HAVE_MPROTECT 1' \
  '#define HAVE_SYS_MMAN_H 1' '#define HAVE_UNISTD_H 1' '#define HAVE_FENV_H 1' '#define HAVE_BUILTIN_CLZ 1' \
  '#define HAVE_GCC_VECTOR_EXTENSIONS 1' '#define TOOLCHAIN_SUPPORTS_ATTRIBUTE_CONSTRUCTOR 1' \
  '#define TOOLCHAIN_SUPPORTS_ATTRIBUTE_DESTRUCTOR 1' > "$X/pixman-config.h"
PIX=$(sed -n '/^pixman_files = files(/,/^)/p' "$X/meson.build" | grep -o "'[a-z0-9-]*\.c'" | tr -d "'")
arc pixman-1 "-DHAVE_CONFIG_H -I$X" $(for f in $PIX; do echo "$X/$f"; done)
mkdir -p "$P/include/pixman-1"; cp "$X/pixman.h" "$X/pixman-version.h" "$P/include/pixman-1/"

# inih: one C file.
arc inih "" "$S/inih/ini.c"; cp "$S/inih/ini.h" "$P/include/"

# speexdsp: only its resampler is used.
D="$S/speexdsp"
sed -e 's/@SIZE16@/int16_t/; s/@USIZE16@/uint16_t/; s/@SIZE32@/int32_t/; s/@USIZE32@/uint32_t/' \
  "$D/include/speex/speexdsp_config_types.h.in" > "$D/include/speex/speexdsp_config_types.h"
arc speexdsp "-DFLOATING_POINT -DEXPORT= -I$D/include" "$D/libspeexdsp/resample.c"
mkdir -p "$P/include/speex"; cp "$D/include/speex/"*.h "$P/include/speex/"

# ICU: the system's libicucore (Shift-JIS and the other game codepages; without ICU liblcf reads only Windows-1252).
# The SDK has the library but only some of its headers: add the missing C API headers of the SDK's ICU version.
mkdir -p "$P/include/unicode"; cp "$SDK/usr/include/unicode/"*.h "$P/include/unicode/"
V=$(sed -n 's/^#define U_ICU_VERSION "\(.*\)"/\1/p' "$SDK/usr/include/unicode/uvernum.h")
[ "$V" = 78.1 ] || { echo "SDK ICU is $V; pin its headers below"; exit 1; }
ICU=https://raw.githubusercontent.com/unicode-org/icu/049e0d6a420629ac7db77256987d083a563287b5/icu4c/source   # release-78.1
for h in common/unicode/ucnv.h common/unicode/ucnv_err.h common/unicode/uenum.h common/unicode/unorm2.h \
         common/unicode/uset.h i18n/unicode/ucsdet.h; do
  curl -sfL -o "$P/include/unicode/$(basename $h)" "$ICU/$h"
done
# liblcf includes the C++ normalizer2.h but calls only the C functions; libicucore exports no C++ API (so liblcf
# builds with ICU's C++ API hidden).
echo '#include <unicode/unorm2.h>' > "$P/include/unicode/normalizer2.h"
ICUARGS=(-DICU_INCLUDE_DIR="$P/include" -DICU_UC_LIBRARY_RELEASE="$SDK/usr/lib/libicucore.tbd"
  -DICU_I18N_LIBRARY_RELEASE="$SDK/usr/lib/libicucore.tbd" -DICU_DATA_LIBRARY_RELEASE="$SDK/usr/lib/libicucore.tbd")

cmk "$S/liblcf" "${ICUARGS[@]}" "-DCMAKE_CXX_FLAGS=-DU_SHOW_CPLUSPLUS_API=0 -DU_SHOW_CPLUSPLUS_HEADER_API=0" -DLIBLCF_ENABLE_TOOLS=OFF -DLIBLCF_ENABLE_TESTS=OFF -DLIBLCF_UPDATE_MIMEDB=OFF -DLIBLCF_ENABLE_INSTALL=ON

# The Player itself: the libretro core as a shared library (a dylib, not a bundle).
B="$S/easyrpg-player/build-ios"; rm -rf "$B"
cmake -S "$S/easyrpg-player" -B "$B" "${IOS[@]}" "${ICUARGS[@]}" -DPLAYER_TARGET_PLATFORM=libretro -DBUILD_SHARED_LIBS=ON \
  -DPLAYER_ENABLE_TESTS=OFF -DPLAYER_WITH_FREETYPE=OFF -DPLAYER_WITH_HARFBUZZ=OFF -DPLAYER_WITH_LHASA=OFF \
  -DPLAYER_WITH_NLOHMANN_JSON=OFF -DPLAYER_WITH_LIBSNDFILE=OFF -DPLAYER_WITH_OPUS=OFF -DPLAYER_WITH_WILDMIDI=OFF \
  -DPLAYER_WITH_FLUIDSYNTH=OFF -DPLAYER_WITH_FLUIDLITE=OFF -DPLAYER_WITH_XMP=OFF -DPLAYER_WITH_SAMPLERATE=OFF \
  -DPLAYER_WITH_MPG123=ON -DPLAYER_WITH_OGGVORBIS=ON -DPLAYER_WITH_SPEEXDSP=ON \
  "-DCMAKE_SHARED_LINKER_FLAGS=-framework CoreFoundation -Wl,-dead_strip -Wl,-exported_symbol,_retro_*"   # only the libretro API, as ares
cmake --build "$B" -j"$J" --target easyrpg_libretro
strip -x "$B/easyrpg_libretro.dylib"
echo "built $B/easyrpg_libretro.dylib ($(du -h "$B/easyrpg_libretro.dylib" | cut -f1))"
