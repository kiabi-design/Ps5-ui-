#!/usr/bin/env bash
# Usage: OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain [APP_VERSION=2.15] [UPDATE_REPO=owner/name] bash ps4/build.sh
set -euo pipefail
T="${OO_PS4_TOOLCHAIN:?set OO_PS4_TOOLCHAIN}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
B="$ROOT/ps4/build"; BIN="$T/bin/linux"
TID=IFPS00001; CID=IV0000-${TID}_00-ITEMZFLOWPS50000; 
# version from the release tag (2.15 or v2.15); the PS4 wants it written as 02.15
APP_VERSION="${APP_VERSION:-2.31}"; APP_VERSION="${APP_VERSION#[vV]}"
[[ "$APP_VERSION" =~ ^([0-9]{1,2})\.([0-9]{1,2})$ ]] || { echo "Bad version '$APP_VERSION': use a tag like 2.15" >&2; exit 1; }
VER=$(printf '%02d.%02d' "$((10#${BASH_REMATCH[1]}))" "$((10#${BASH_REMATCH[2]}))")
# repository whose releases the app checks; GitHub Actions fills GITHUB_REPOSITORY itself
UPDATE_REPO="${UPDATE_REPO:-${GITHUB_REPOSITORY:-kiabi-design/Ps5-ui-}}"
[[ "$UPDATE_REPO" =~ ^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$ ]] || UPDATE_REPO=""
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
rm -rf "$B"; mkdir -p "$B"/{obj,sce_sys/about,sce_module,assets/fonts,assets/buttons,assets/trophies,assets/battery,assets/webtheme,assets/forest,assets/sounds,daemon,payload,Media}
FLAGS="--target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O3 -march=btver2 -DGRAPHICS_USES_FONT -isysroot $T -isystem $T/include/c++/v1 -isystem $T/include -I$B/obj -I$T/samples/_common -idirafter $ROOT/include"
printf '#define APP_VERSION "%s"\n#define UPDATE_REPO "%s"\n' "$APP_VERSION" "$UPDATE_REPO" > "$B/obj/version.h"
# same class, members made public so the app can write to the framebuffer directly
sed '/^class Scene2D/,/{/ s/{/{ public:/' "$T/samples/_common/graphics.h" > "$B/obj/graphics.h"
curl -fsSL https://github.com/TryGhost/node-sqlite3/archive/refs/tags/v5.1.7.tar.gz | tar xz -C "$B/obj" node-sqlite3-5.1.7/deps/sqlite-autoconf-3440200.tar.gz
tar xzf "$B/obj/node-sqlite3-5.1.7/deps/sqlite-autoconf-3440200.tar.gz" -C "$B/obj"
clang++ $FLAGS -I"$B/obj/sqlite-autoconf-3440200" -c "$ROOT/ps4/main.cpp" -o "$B/obj/main.o"
clang++ $FLAGS -c "$T/samples/_common/graphics.cpp" -o "$B/obj/graphics.o"
clang++ $FLAGS -c "$ROOT/ps4/daemon.cpp" -o "$B/obj/daemon.o"
# SQLite (pinned above) to read the trophy database
clang --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -isysroot $T -isystem $T/include -DSQLITE_THREADSAFE=0 \
  -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_TEMP_STORE=3 -c "$B/obj/sqlite-autoconf-3440200/sqlite3.c" -o "$B/obj/sqlite3.o"
link() { out="$1"; shift; ld.lld -m elf_x86_64 -pie --script "$T/link.x" --eh-frame-hdr -L"$T/lib" "$@" "$T/lib/crt1.o" \
  -lc -lkernel -lc++ -lSceVideoOut -lSceSysmodule -lSceFreeType -lScePad -lSceUserService -lSceRtc -lSceSystemService -lSceLncUtil -lSceImeDialog -lSceCommonDialog -o "$out"; }
link "$B/obj/app.elf" "$B/obj/main.o" "$B/obj/graphics.o" "$B/obj/sqlite3.o" -lSceShellCoreUtil -lSceSystemStateMgr -lSceHttp -lSceSsl -lSceNet -lSceAudioOut
link "$B/obj/daemon.elf" "$B/obj/daemon.o"
# AutoRun payload: a plain ELF without libraries or relocations
clang --target=x86_64-pc-freebsd12-elf -ffreestanding -fno-builtin -fno-stack-protector -fPIE -O2 -Wall -isystem $T/include \
  -c "$ROOT/ps4/autostart.c" -o "$B/obj/autostart.o"
ld.lld -m elf_x86_64 -pie -e _start --script "$T/link.x" "$B/obj/autostart.o" -o "$B/payload/autostart.bin"
cd "$B"
"$BIN/create-fself" -in=obj/app.elf -out=obj/app.oelf --eboot eboot.bin --paid 0x3800000000000011
"$BIN/create-fself" -in=obj/daemon.elf -out=obj/daemon.oelf --eboot daemon/daemon.self --paid 0x3800000000000011
cp "$ROOT/App-Media-Assets/Media/jb.prx" Media/
cp "$ROOT"/App-Media-Assets/assets/buttons/btn_{l1,r1,X,sq,tri,options}.png assets/buttons/
cp "$ROOT"/App-Media-Assets/assets/trophies/*.png assets/trophies/
cp "$ROOT"/App-Media-Assets/assets/sounds/*.pcm assets/sounds/
cp "$ROOT"/App-Media-Assets/assets/battery/*.png assets/battery/
cp "$ROOT"/App-Media-Assets/assets/webtheme/* assets/webtheme/
cp "$ROOT"/App-Media-Assets/assets/forest/* assets/forest/
S="$T/samples/hello_world"
cp "$S/sce_sys/about/right.sprx" sce_sys/about/
cp "$S/sce_module/"*.prx sce_module/
cp "$ROOT/ps4/icon0.png" "$ROOT/ps4/icon0_08.png" sce_sys/
cp "$ROOT/App-Media-Assets/assets/fonts/HelveticaWorld-Multi.ttf" assets/fonts/default.ttf
sfo() { "$BIN/PkgTool.Core" sfo_setentry sce_sys/param.sfo "$1" --type "$2" --maxsize "$3" --value "$4"; }
"$BIN/PkgTool.Core" sfo_new sce_sys/param.sfo
sfo APP_TYPE Integer 4 0;            sfo ATTRIBUTE Integer 4 18
sfo DOWNLOAD_DATA_SIZE Integer 4 0;  sfo SYSTEM_VER Integer 4 0
sfo APP_VER Utf8 8 $VER;             sfo VERSION Utf8 8 $VER
sfo CATEGORY Utf8 4 gde;              sfo CONTENT_ID Utf8 48 $CID
sfo TITLE_ID Utf8 12 $TID;           sfo TITLE Utf8 128 "Orbita"
sfo TITLE_08 Utf8 128 "Орбита"
sfo TITLE_21 Utf8 128 "أوربيتا"
"$BIN/create-gp4" -out pkg.gp4 --content-id=$CID --files "eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png sce_sys/icon0_08.png sce_module/libc.prx sce_module/libSceFios2.prx assets/fonts/default.ttf daemon/daemon.self payload/autostart.bin Media/jb.prx $(ls assets/buttons/*.png assets/trophies/*.png assets/battery/*.png assets/webtheme/* assets/forest/* assets/sounds/*.pcm | tr '\n' ' ')"
sed -i 's,<rootdir>,<rootdir><dir targ_name="daemon" /><dir targ_name="payload" /><dir targ_name="Media" />,;s,<dir targ_name="assets">,&<dir targ_name="buttons" /><dir targ_name="trophies" /><dir targ_name="sounds" /><dir targ_name="battery" /><dir targ_name="webtheme" /><dir targ_name="forest" />,' pkg.gp4
"$BIN/PkgTool.Core" pkg_build pkg.gp4 .
"$BIN/PkgTool.Core" pkg_validate $CID.pkg
mv $CID.pkg "Orbita-$APP_VERSION.pkg"
echo "Built ps4/build/Orbita-$APP_VERSION.pkg (update repository: ${UPDATE_REPO:-none})"
