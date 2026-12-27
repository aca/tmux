#!/bin/sh

if [ "x$(uname)" = "xOpenBSD" ]; then
	[ -z "$AUTOMAKE_VERSION" ] && export AUTOMAKE_VERSION=1.15
	[ -z "$AUTOCONF_VERSION" ] && export AUTOCONF_VERSION=2.69
fi

die()
{
    echo "$@" >&2
    exit 1
}

# pkg-config and Automake may be installed under different prefixes.
if pkg_config=$(command -v "${PKG_CONFIG:-pkg-config}") &&
    pkg_config=$(realpath "$pkg_config" 2>/dev/null); then
    pkg_aclocal=${pkg_config%/bin/*}/share/aclocal
    if [ -f "$pkg_aclocal/pkg.m4" ]; then
        export ACLOCAL_PATH="${ACLOCAL_PATH:+$ACLOCAL_PATH:}$pkg_aclocal"
    fi
fi

mkdir -p etc
aclocal || die "aclocal failed"
automake --add-missing --force-missing --copy --foreign || die "automake failed"
autoreconf || die "autoreconf failed"
