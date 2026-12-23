#!/usr/bin/env bash
# Klimt build. Deps (Fedora): gtkmm4.0-devel libadwaita-devel spdlog-devel cmake gcc-c++ zip
#   + (s007) libpng-devel libjpeg-turbo-devel libtiff-devel libzip-devel
#   + (s049) libwebp-devel
#   + (s067) lcms2-devel
#   optional: (s085) LibRaw-devel -- camera RAW; (s086) onnxruntime-devel -- local AI;
#             (s098) libheif-devel + libheif-freeworld (RPM Fusion: the HEVC decoder) -- HEIC read
#   (Ubuntu/Debian: libgtkmm-4.0-dev libadwaita-1-dev libspdlog-dev cmake g++ zip
#    + libpng-dev libjpeg-turbo8-dev libtiff-dev libzip-dev libwebp-dev liblcms2-dev).
# Optional, for faster builds: ccache ninja-build mold (or lld).
set -e
cd "$(dirname "${BASH_SOURCE[0]}")"

# ── Dependencies ──────────────────────────────────────────────────────────────
# If something the build needs is missing, say what it is and print the line
# that installs it. This never installs anything itself.
#   ./build.sh --deps        only check; lists the optional extras too
#   SKIP_DEPS=1 ./build.sh   build without checking
# req/opt | test (any one passing will do) | what it is | Fedora | Debian/Ubuntu | Arch
DEPS=(
    "req|cmd:cmake|cmake (runs the build)|cmake|cmake|cmake"
    "req|cmd:c++|a C++ compiler|gcc-c++|g++|gcc"
    "req|cmd:make,cmd:ninja|make|make|make|make"
    "req|cmd:pkg-config|pkg-config (finds libraries)|pkgconf-pkg-config|pkg-config|pkgconf"
    "req|cmd:glib-compile-resources|GLib tools (pack the icons)|glib2-devel|libglib2.0-dev-bin|glib2-devel"
    "req|pc:gtkmm-4.0|gtkmm 4 (the windows and buttons)|gtkmm4.0-devel|libgtkmm-4.0-dev|gtkmm-4.0"
    "req|pc:spdlog,hdr:spdlog/spdlog.h|spdlog (logging)|spdlog-devel|libspdlog-dev|spdlog"
    "req|pc:libadwaita-1 >= 1.4|libadwaita 1.4 or newer|libadwaita-devel|libadwaita-1-dev|libadwaita"
    "req|pc:lcms2 >= 2.9|Little CMS (color management)|lcms2-devel|liblcms2-dev|lcms2"
    "req|pc:libpng|libpng (PNG images)|libpng-devel|libpng-dev|libpng"
    "req|pc:libjpeg,hdr:jpeglib.h|libjpeg (JPEG images)|libjpeg-turbo-devel|libjpeg-dev|libjpeg-turbo"
    "req|pc:libtiff-4,hdr:tiffio.h|libtiff (TIFF images)|libtiff-devel|libtiff-dev|libtiff"
    "req|pc:libwebpmux|libwebp (WebP images)|libwebp-devel|libwebp-dev|libwebp"
    "req|pc:libzip|libzip|libzip-devel|libzip-dev|libzip"
    "req|pc:zlib,hdr:zlib.h|zlib (compression)|zlib-ng-compat-devel|zlib1g-dev|zlib"
    "opt|pc:libraw_r|LibRaw (camera RAW photos)|LibRaw-devel|libraw-dev|libraw"
    "opt|pc:libheif|libheif (HEIC photos)|libheif-devel|libheif-dev|libheif"
    "opt|pc:libonnxruntime,hdr:onnxruntime_cxx_api.h,hdr:onnxruntime/onnxruntime_cxx_api.h,hdr:onnxruntime/core/session/onnxruntime_cxx_api.h|ONNX Runtime (local AI masking)|onnxruntime-devel|-|onnxruntime-cpu"
)

dep_found() {   # dep_found "kind:name,kind:name" -- true if any one is here
    local t m IFS=,
    for t in $1; do
        case $t in
            cmd:*)  if command -v "${t#cmd:}" >/dev/null 2>&1; then return 0; fi ;;
            pc:*)   if pkg-config --exists "${t#pc:}" >/dev/null 2>&1; then return 0; fi ;;
            hdr:*)  if echo "#include <${t#hdr:}>" | "${CXX:-c++}" -E -x c++ - >/dev/null 2>&1; then return 0; fi ;;
            perl:*) m="${t#perl:}"
                    if perl -e "use ${m// /; use };" >/dev/null 2>&1; then return 0; fi ;;
        esac
    done
    return 1
}

check_deps() {   # check_deps req|opt -- lists what's missing; true if nothing is
    local want=$1 col=0 tool="" ids="" row need test what fed deb arch pkg
    local lacking=() pkgs=()
    if [ -r /etc/os-release ]; then ids=" $(. /etc/os-release; echo "${ID:-} ${ID_LIKE:-}") "; fi
    case $ids in
        *" fedora "*|*" rhel "*)   tool="sudo dnf install"; col=1 ;;
        *" debian "*|*" ubuntu "*) tool="sudo apt install"; col=2 ;;
        *" arch "*)                tool="sudo pacman -S --needed"; col=3 ;;
    esac
    for row in "${DEPS[@]}"; do
        IFS='|' read -r need test what fed deb arch <<< "$row"
        if [ "$need" != "$want" ] || dep_found "$test"; then continue; fi
        case $col in 1) pkg=$fed ;; 2) pkg=$deb ;; 3) pkg=$arch ;; *) pkg="-" ;; esac
        if [ $col != 0 ] && [ "$pkg" = "-" ]; then what="$what -- not packaged for this system"; fi
        lacking+=("$what")
        if [ "$pkg" != "-" ] && [[ " ${pkgs[*]-} " != *" $pkg "* ]]; then pkgs+=("$pkg"); fi
    done
    if [ ${#lacking[@]} -eq 0 ]; then return 0; fi
    echo ""
    if [ "$want" = req ]; then echo "Klimt needs these before it can build:"
    else echo "Optional -- Klimt builds without these, but does more with them:"; fi
    echo ""
    printf '    %s\n' "${lacking[@]}"
    echo ""
    if [ ${#pkgs[@]} -gt 0 ]; then
        echo "To install:"
        echo ""
        echo "    $tool ${pkgs[*]}"
        echo ""
    elif [ $col = 0 ]; then
        echo "Install the development packages for these with your system's package manager."
        echo ""
    fi
    return 1
}

if [ "${1:-}" = "--deps" ]; then
    ok=0
    if check_deps req; then echo "Klimt: everything needed to build is installed."; else ok=1; fi
    check_deps opt || true
    exit $ok
elif [ "${SKIP_DEPS:-0}" != 1 ] && ! check_deps req; then
    echo "Then run this again. (Nothing was installed or built."
    echo "To build without this check: SKIP_DEPS=1 ./build.sh)"
    exit 1
fi
# ──────────────────────────────────────────────────────────────────────────────

# Ninja when it's installed (a fresh build dir only -- an old Makefile
# build keeps its generator). ccache / mold / lld: CMakeLists.txt finds them.
gen=()
if [ ! -f build/CMakeCache.txt ] && command -v ninja >/dev/null 2>&1; then gen=(-G Ninja); fi
cmake -B build "${gen[@]}"
cmake --build build --parallel "$(nproc)"
echo ""
echo "Built: ./build/klimt  and  ./build/klimt_selftest"
echo "Smoke: ./build/klimt_selftest"
