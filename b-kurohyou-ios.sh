#!/bin/sh
# Builds build/Kurohyou-iOS-<version>.ipa on a Mac with Xcode and ldid. A shorter b-ios.sh, which
# upstream's build uses: no .deb, and the app is built once instead of twice.
# The .ipa isn't signed for any account. A sideloading app does that when it's installed.

set -ex

cd "$(dirname "$0")"

APP_VERSION="$(cat ios/VERSION)"
BUILD_NUMBER="${BUILD_NUMBER:-0}"
VERSION="${APP_VERSION}-${BUILD_NUMBER}"

mkdir -p build build-ios
cd build-ios
rm -rf Payload PPSSPP.app

# Listed as a source file, so it has to be there before the project is generated. iosbundle.sh reads
# the version for Info.plist from it, and needs this format.
echo "const char *PPSSPP_GIT_VERSION = \"v${VERSION}-g$(git rev-parse --short HEAD)\";" > git-version.cpp
echo "#define PPSSPP_GIT_VERSION_NO_UPDATE 1" >> git-version.cpp

cmake -DCMAKE_TOOLCHAIN_FILE=../cmake/Toolchains/ios.cmake -GXcode ..
xcodebuild -project PPSSPP.xcodeproj -scheme PPSSPP -sdk iphoneos -configuration Release -quiet build CODE_SIGNING_REQUIRED=NO CODE_SIGNING_ALLOWED=NO

mkdir Payload
cp -Rf Release-iphoneos/PPSSPP.app Payload/PPSSPP.app

# iosbundle.sh writes upstream's kind of version, 1.17.1 as 10017.1.
plutil -replace CFBundleShortVersionString -string "${APP_VERSION}" Payload/PPSSPP.app/Info.plist
plutil -replace CFBundleVersion -string "${BUILD_NUMBER}" Payload/PPSSPP.app/Info.plist

# The same entitlements as upstream's builds have.
cat > ent.xml <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>platform-application</key>
    <true/>
    <key>com.apple.private.security.storage.AppDataContainers</key>
    <true/>
    <key>com.apple.private.security.storage.MobileDocuments</key>
    <true/>
    <key>com.apple.private.security.container-required</key>
    <false/>
    <key>com.apple.private.security.no-container</key>
    <true/>
    <key>com.apple.private.security.no-sandbox</key>
    <true/>
    <key>com.apple.developer.kernel.extended-virtual-addressing</key>
    <true/>
    <key>com.apple.developer.kernel.increased-memory-limit</key>
    <true/>
    <key>com.apple.security.iokit-user-client-class</key>
    <array>
        <string>AGXDeviceUserClient</string>
        <string>IOMobileFramebufferUserClient</string>
        <string>IOSurfaceRootUserClient</string>
    </array>
    <key>get-task-allow</key>
    <true/>
</dict>
</plist>
EOF
ldid -Sent.xml Payload/PPSSPP.app/PPSSPP

plutil -p Payload/PPSSPP.app/Info.plist | grep -E 'DisplayName|BundleIdentifier|Version'

rm -f ../build/Kurohyou-iOS-*.ipa
zip -qr9 "../build/Kurohyou-iOS-${VERSION}.ipa" Payload
