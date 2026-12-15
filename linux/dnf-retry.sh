#!/bin/sh
# Run dnf with the given arguments, retrying on failure.
#
# The CI repo files point at a single mirror (baseurl, no metalink). When that mirror is in the
# middle of a sync, or a proxy serves a stale repomd.xml, dnf can fetch metadata that no longer
# matches ("Checksum error ... Unable to read zchunk lead", 404 on a repodata file) and fails.
# Such failures clear within minutes, so drop the cached metadata, wait and try again. A failure
# that persists still fails the job after the last attempt.
#
# Environment: DNF_ATTEMPTS (default 4), DNF_RETRY_DELAY in seconds (default 60).
attempts=${DNF_ATTEMPTS:-4}
delay=${DNF_RETRY_DELAY:-60}
i=1
while :; do
    dnf "$@" && exit 0
    if [ "$i" -ge "$attempts" ]; then
        echo "dnf $*: failed $attempts times, giving up" >&2
        exit 1
    fi
    echo "dnf $*: attempt $i/$attempts failed, cleaning metadata and retrying in ${delay}s" >&2
    dnf clean all
    sleep "$delay"
    i=$((i + 1))
done
