#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build App/Notices
xcodebuild -version
swiftc App/VideoLink.swift Tests/main.swift -o build/link-tests
build/link-tests
swift Scripts/Icon.swift
curl -fsSL --retry 3 https://raw.githubusercontent.com/alexeichhorn/YouTubeKit/7618e15c0fe10c8b0aff86b7241cd90cbe447f35/LICENSE -o App/Notices/YouTubeKit.txt
curl -fsSL --retry 3 https://raw.githubusercontent.com/Phisto/swift-lame/d85ee80128d7cc36796c984463cfd75b1d38587d/LICENSE -o App/Notices/LAME.txt
xcodegen generate --spec project.yml
xcodebuild -project TubePocket.xcodeproj -scheme TubePocket \
  -configuration Release -destination 'generic/platform=iOS' -sdk iphoneos \
  -derivedDataPath "$PWD/build/DerivedData" \
  CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO CODE_SIGN_IDENTITY="" \
  build

app="$PWD/build/DerivedData/Build/Products/Release-iphoneos/TubePocket.app"
plutil -lint "$app/Info.plist"
test "$(plutil -extract CFBundleExecutable raw "$app/Info.plist")" = TubePocket
test -s "$app/TubePocket"
xcrun lipo "$app/TubePocket" -verify_arch arm64
test -s "$app/Assets.car"
find "$app" -name 'yt_ejs_helper.js' -size +0c | grep -q .
find "$app" -name 'YouTubeKit.txt' -size +0c | grep -q .
find "$app" -name 'LAME.txt' -size +0c | grep -q .
stage=$(mktemp -d "$PWD/build/ipa.XXXXXX")
mkdir "$stage/Payload"
ditto "$app" "$stage/Payload/TubePocket.app"
(
  cd "$stage"
  zip -qry TubePocket.ipa Payload
  unzip -tq TubePocket.ipa
  shasum -a 256 TubePocket.ipa > TubePocket.ipa.sha256
)
mkdir -p build/output
cp "$stage/TubePocket.ipa" "$stage/TubePocket.ipa.sha256" build/output/
