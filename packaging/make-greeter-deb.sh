#!/bin/sh
# Build the plasma-mobile-greeter .deb (run inside the packaging/Dockerfile image,
# from the repository root, after make-deb.sh, which clears the output directory):
#   packaging/make-greeter-deb.sh [VERSION]
# A login screen for greetd with the PIN pad of the Plasma Mobile lock screen. It takes
# over from phrog by a drop-in for greetd.service; removing the package gives phrog back.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
UPSTREAM=$(sed -n 's/^set(PROJECT_VERSION "\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
VERSION=${1:-$UPSTREAM+mobile0}
NAME=plasma-mobile-greeter
ARCH=$(dpkg --print-architecture)
OUT=$ROOT/packaging/out
PKG=$OUT/pkg-greeter
BUILD=$OUT/build-greeter
rm -rf "$PKG" "$BUILD"
mkdir -p "$PKG/DEBIAN" "$BUILD"

cmake -Wno-dev -S "$ROOT/greeter" -B "$BUILD" \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX=/usr >/dev/null
cmake --build "$BUILD" -j"$(nproc)"
DESTDIR=$PKG cmake --install "$BUILD" >/dev/null

SIZE=$(du -sk "$PKG" | cut -f1)
cat > "$PKG/DEBIAN/control" <<EOC
Package: $NAME
Version: $VERSION
Architecture: $ARCH
Maintainer: DayDve <daydve@smbit.pro>
Installed-Size: $SIZE
Depends: greetd, dbus-daemon, kwin-wayland, plasma-mobile, plasma-keyboard, qml6-module-org-kde-plasma-workspace, libqt6network6, libqt6quick6, libkf6configcore6, libkf6i18n6, libkf6i18nqml6
Recommends: phrog
Section: kde
Priority: optional
Homepage: https://github.com/DayDve/plasma-mobile-folio-tune
Description: login screen of Plasma Mobile for greetd
 Asks for the PIN or password right after boot with the PIN pad of the lock
 screen: no list of users and no choice of session, when there is one user.
 With several users, or when it fails to start, phrog is shown instead.
EOC
printf '%s\n' /etc/greetd/$NAME.toml /etc/pam.d/$NAME > "$PKG/DEBIAN/conffiles"
# greetd itself is not restarted: that would end the running session
cat > "$PKG/DEBIAN/postinst" <<'EOC'
#!/bin/sh
set -e
[ -d /run/systemd/system ] && systemctl daemon-reload || true
EOC
cp "$PKG/DEBIAN/postinst" "$PKG/DEBIAN/postrm"
chmod 755 "$PKG/DEBIAN/postinst" "$PKG/DEBIAN/postrm"

dpkg-deb --root-owner-group -Zxz --build "$PKG" "$OUT/${NAME}_${VERSION}_$ARCH.deb"
dpkg-deb -c "$OUT/${NAME}_${VERSION}_$ARCH.deb"
