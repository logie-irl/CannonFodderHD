#!/bin/sh
# Package CannonFodderHD as a double-clickable macOS app.
#
#   brew install cmake sdl3
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
#   sh tools/make_app.sh                          # CannonFodderHD.app: no game inside, the
#                                                 # launcher asks for your disks: shareable
#   sh tools/make_app.sh --with-data FOLDER       # with your 3 IPF disks inside (a folder
#                                                 # holding them, or the 3 files)
#   sh tools/make_app.sh --with-data D1.ipf D2.ipf D3.ipf
#
# The app carries its own SDL3 and is ad-hoc signed (enough for the Mac that built it).
# Settings: ~/Library/Application Support/CannonFodderHD/CannonFodderHD/.
# An app with the game inside is for your own use only: never share it.
set -eu
BUILD=build
APP=CannonFodderHD.app
DATA=""
while [ $# -gt 0 ]; do
  case "$1" in
    --with-data) shift; [ $# -ge 1 ] || { echo "--with-data needs your disks (a folder or 3 IPF files)" >&2; exit 1; }
      while [ $# -gt 0 ] && [ "${1#--}" = "$1" ] && { [ -d "$1" ] || [ -f "$1" ]; }; do DATA="$DATA
$1"; shift; done ;;
    --build) BUILD=$2; shift 2 ;;
    --app) APP=$2; shift 2 ;;
    *) echo "unknown: $1" >&2; exit 1 ;;
  esac
done
BIN="$BUILD/cannonfodder"
ROOT=$(cd "$(dirname "$0")/.." && pwd)
[ -x "$BIN" ] || { echo "$BIN not found: build first (see the top of this file)" >&2; exit 1; }

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/Frameworks"
cp "$BIN" "$APP/Contents/MacOS/cannonfodder"

# --- bundle SDL3 ---
REF=$(otool -L "$BIN" | awk '/libSDL3.*\.dylib/ {print $1; exit}')
[ -n "$REF" ] || { echo "the program does not link libSDL3" >&2; exit 1; }
case "$REF" in
  @rpath/*|@loader_path/*|@executable_path/*)
    NAME=$(basename "$REF"); LIB=""
    for d in "$(brew --prefix sdl3 2>/dev/null)/lib" /opt/homebrew/lib /usr/local/lib; do
      [ -f "$d/$NAME" ] && { LIB="$d/$NAME"; break; }
    done
    [ -n "$LIB" ] || { echo "cannot find $NAME (is SDL3 installed with Homebrew?)" >&2; exit 1; } ;;
  *) LIB="$REF"; NAME=$(basename "$REF") ;;
esac
cp -L "$LIB" "$APP/Contents/Frameworks/$NAME"
chmod u+w "$APP/Contents/Frameworks/$NAME"
install_name_tool -id "@executable_path/../Frameworks/$NAME" "$APP/Contents/Frameworks/$NAME"
install_name_tool -change "$REF" "@executable_path/../Frameworks/$NAME" "$APP/Contents/MacOS/cannonfodder"
install_name_tool -add_rpath "@executable_path/../Frameworks" "$APP/Contents/MacOS/cannonfodder" 2>/dev/null || true

# --- icon ---
ICONSET=$(mktemp -d)/CannonFodderHD.iconset
mkdir -p "$ICONSET"
for s in 16 32 128 256 512; do
  sips -z $s $s "$ROOT/assets/cannonfodderhd.png" --out "$ICONSET/icon_${s}x${s}.png" >/dev/null
  sips -z $((s * 2)) $((s * 2)) "$ROOT/assets/cannonfodderhd.png" --out "$ICONSET/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/CannonFodderHD.icns" || echo "icon skipped"

# --- your disks, if asked: Resources/disk1.ipf .. disk3.ipf (each where its directory says) ---
if [ -n "$DATA" ]; then
  LIST=$(mktemp)
  echo "$DATA" | while IFS= read -r p; do
    [ -n "$p" ] || continue
    if [ -d "$p" ]; then find "$p" -maxdepth 1 -iname "*.ipf"; else echo "$p"; fi
  done > "$LIST"
  while IFS= read -r f; do
    n=$("$BIN" --probe "$f")
    if [ "$n" -ge 1 ] 2>/dev/null; then cp "$f" "$APP/Contents/Resources/disk$n.ipf"; echo "disk $n: $f"; fi
  done < "$LIST"
  rm -f "$LIST"
  for n in 1 2 3; do
    [ -f "$APP/Contents/Resources/disk$n.ipf" ] || { echo "disk $n not found among your files" >&2; rm -rf "$APP"; exit 1; }
  done
  echo "Disks bundled: this app is for your own use only, do not share it."
fi

NAME=$(basename "$APP" .app)
ID=$(echo "$NAME" | tr " " "-" | tr -cd "A-Za-z0-9-" | tr "A-Z" "a-z")
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>$NAME</string>
  <key>CFBundleDisplayName</key><string>$NAME</string>
  <key>CFBundleIdentifier</key><string>io.github.logie-irl.$ID</string>
  <key>CFBundleExecutable</key><string>cannonfodder</string>
  <key>CFBundleIconFile</key><string>CannonFodderHD</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleVersion</key><string>0.1</string>
  <key>CFBundleShortVersionString</key><string>0.1</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>LSApplicationCategoryType</key><string>public.app-category.action-games</string>
</dict>
</plist>
PLIST

codesign --force --deep --sign - "$APP"
echo "Built $APP"
