#!/bin/sh
# Move the -dbgsym packages (.deb on Debian, .ddeb on Ubuntu) of a Debian/Ubuntu build out of the
# repository upload, and drop them from its .changes file(s), so reprepro processincoming only gets
# the packages that are published. The debug packages are kept for crash analysis, not published.
#
# Usage: split-dbgsym.sh <dir with .changes and the files it lists> <debug dir>
set -eu

dir=$1
debugdir=$2

mkdir -p "$debugdir"
for f in "$dir"/*-dbgsym_*.deb "$dir"/*-dbgsym_*.ddeb; do
	[ -e "$f" ] || continue
	mv -v "$f" "$debugdir"/
done

for changes in "$dir"/*.changes; do
	[ -e "$changes" ] || { echo "no .changes file in $dir" >&2; exit 1; }
	# Remove the dbgsym package from the Binary field, its Description line, and its lines in the
	# Checksums-Sha1, Checksums-Sha256 and Files lists: what dpkg-genchanges writes without them.
	sed -i \
		-e '/^Binary:/s/ [^ ]*-dbgsym\b//g' \
		-e '/^ [^ ]*-dbgsym - /d' \
		-e '/^ .* [^ ]*-dbgsym_[^ ]*\.d\?deb$/d' \
		"$changes"
	if grep -q -- '-dbgsym' "$changes"; then
		echo "$changes still mentions -dbgsym:" >&2
		cat "$changes" >&2
		exit 1
	fi
	# Every file the .changes still lists must be present.
	dcmd ls -l "$changes"
done
