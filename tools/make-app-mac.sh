#!/bin/sh
# Builds NFSU.app from the macOS build (tools/build-mac.sh) with icon, licenses and the SDL libraries inside
# (docs/macos.md). Same steps as in re-gruntz tools/make-app-mac.sh.
#   tools/make-app-mac.sh [--install]    output .local/NFSU.app, --install also puts it into /Applications
# The game data is not part of the app (it is not ours): the program looks next to the app, then in ~/Games/nfsu.
# Signed ad hoc by default, which is enough on the Mac that built it. CODESIGN_IDENTITY="Developer ID Application: ..."
# signs with a certificate instead.
set -eu
cd "$(dirname "$0")/.."
identity="${CODESIGN_IDENTITY:--}"
bundle_id=de.malura.re-nfsu
exe=.local/build-mac/app/nfsu
app=.local/NFSU.app
[ -x "$exe" ] || { echo "no program at $exe, build first: sh tools/build-mac.sh" >&2; exit 1; }
linked=$(otool -L "$exe" | awk '/libSDL2/ {print $1; exit}')
[ -n "$linked" ] || { echo "$exe does not link SDL2" >&2; exit 1; }
prefix=$(brew --prefix)
sdl2=$(realpath "$linked")
# SDL2 from Homebrew is sdl2-compat, which loads SDL3 next to itself at run time.
sdl3=$(realpath "$prefix/lib/libSDL3.dylib")

rm -rf .local/NFSU.app
mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks" "$app/Contents/Resources/licenses"
cp "$exe" "$app/Contents/MacOS/nfsu"
cp "$sdl2" "$app/Contents/Frameworks/libSDL2-2.0.0.dylib"
cp "$sdl3" "$app/Contents/Frameworks/libSDL3.dylib"
chmod u+w "$app/Contents/Frameworks/"*.dylib
cp app/macos/nfsu.icns "$app/Contents/Resources/nfsu.icns"
cp LICENSE NOTICE THIRD_PARTY.md "$app/Contents/Resources/licenses/"
cp "$prefix/opt/sdl2-compat/LICENSE.txt" "$app/Contents/Resources/licenses/sdl2-compat.txt"
cp "$prefix/opt/sdl3/LICENSE.txt" "$app/Contents/Resources/licenses/sdl3.txt"

version=$(git describe --tags --abbrev=0 2>/dev/null | sed 's/^v//')
build=$(git rev-list --count HEAD)
# The app needs the newest macOS that any of its binaries asks for (Homebrew builds for the system it runs on).
minos=$(for f in "$app/Contents/MacOS/nfsu" "$app/Contents/Frameworks/"*.dylib; do
  vtool -show-build "$f" | awk '/minos/ {print $2}'
done | sort -t . -k 1,1n -k 2,2n | tail -1)
cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleName</key><string>NFSU</string>
	<key>CFBundleDisplayName</key><string>NFSU</string>
	<key>CFBundleIdentifier</key><string>$bundle_id</string>
	<key>CFBundleExecutable</key><string>nfsu</string>
	<key>CFBundleIconFile</key><string>nfsu</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>${version:-0}</string>
	<key>CFBundleVersion</key><string>$build</string>
	<key>LSMinimumSystemVersion</key><string>$minos</string>
	<key>LSApplicationCategoryType</key><string>public.app-category.racing-games</string>
	<key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
plutil -lint -s "$app/Contents/Info.plist"

# install_name_tool warns every time that it breaks the signature, codesign below repairs that.
name_tool() { install_name_tool "$@" 2>&1 | grep -v 'will invalidate the code signature' >&2 || true; }
name_tool -id "@rpath/libSDL2-2.0.0.dylib" "$app/Contents/Frameworks/libSDL2-2.0.0.dylib"
name_tool -id "@rpath/libSDL3.dylib" "$app/Contents/Frameworks/libSDL3.dylib"
name_tool -change "$linked" "@rpath/libSDL2-2.0.0.dylib" "$app/Contents/MacOS/nfsu"
# Search paths into Homebrew that the build left behind would win over the copies in the app: drop them all.
for f in "$app/Contents/MacOS/nfsu" "$app/Contents/Frameworks/"*.dylib; do
  for rp in $(otool -l "$f" | awk '/LC_RPATH/ {f=1} f && / path / {print $2; f=0}'); do
    name_tool -delete_rpath "$rp" "$f"
  done
done
name_tool -add_rpath "@executable_path/../Frameworks" "$app/Contents/MacOS/nfsu"
if otool -L -l "$app/Contents/MacOS/nfsu" "$app/Contents/Frameworks/"*.dylib | grep "$prefix"; then
  echo "a library still points into $prefix (above)" >&2
  exit 1
fi
# arm64 starts nothing without a valid signature.
codesign --force --sign "$identity" "$app/Contents/Frameworks/libSDL2-2.0.0.dylib" "$app/Contents/Frameworks/libSDL3.dylib"
codesign --force --sign "$identity" "$app"
codesign --verify --strict --deep "$app"
echo "built $app"

if [ "${1:-}" = "--install" ]; then
  target=/Applications/NFSU.app
  if [ -e "$target" ]; then
    old=$(plutil -extract CFBundleIdentifier raw "$target/Contents/Info.plist" 2>/dev/null || true)
    [ "$old" = "$bundle_id" ] || { echo "$target is another app ($old), not replaced" >&2; exit 1; }
  fi
  rsync -a --delete "$app/" "$target/"
  touch "$target"  # otherwise Finder and Dock keep the old icon
  codesign --verify --strict --deep "$target"
  echo "installed $target"
fi
