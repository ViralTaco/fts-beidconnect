#!/bin/sh
# Prepare an sbuild chroot's APT sources for cross-building.
#
# Usage: sbuild-cross-sources.sh CHROOT_DIR BUILD_ARCH HOST_ARCH [HOST_MIRROR]
#
# Does nothing for a native build (BUILD_ARCH = HOST_ARCH), or when no
# HOST_MIRROR is given, because the chroot's own mirror then already serves
# the host architecture (as Debian's mirrors do for all release architectures).
#
# When the host architecture lives on a different archive (e.g. Ubuntu, whose
# arm64 packages are on ports.ubuntu.com instead of archive.ubuntu.com), every
# "deb" line of the chroot's sources.list is restricted to BUILD_ARCH and
# duplicated for HOST_ARCH pointing at HOST_MIRROR, with the same suite and
# components. sbuild itself adds HOST_ARCH as a foreign dpkg architecture.
set -eu

chroot_dir=$1
build_arch=$2
host_arch=$3
host_mirror=${4:-}

[ "$build_arch" != "$host_arch" ] || exit 0
[ -n "$host_mirror" ] || exit 0

apt_dir=$chroot_dir/etc/apt
list=$apt_dir/sources.list

# Only one-line sources.list entries are rewritten; fail loudly rather than
# leave deb822 sources that would make apt fetch HOST_ARCH from the wrong archive.
if ls "$apt_dir"/sources.list.d/*.sources >/dev/null 2>&1; then
    echo "error: deb822 sources in $apt_dir/sources.list.d are not supported" >&2
    exit 1
fi
if ! grep -q '^deb[[:space:]]' "$list"; then
    echo "error: no deb lines in $list" >&2
    exit 1
fi

awk -v b="$build_arch" -v h="$host_arch" -v m="$host_mirror" '
    /^deb[ \t]/ && $2 !~ /^\[/ {
        rest = $0
        sub(/^deb[ \t]+/, "", rest)
        print "deb [arch=" b "] " rest
        sub(/^[^ \t]+/, m, rest)
        print "deb [arch=" h "] " rest
        next
    }
    { print }
' "$list" > "$list.new"
mv "$list.new" "$list"
echo "== $list =="
cat "$list"
