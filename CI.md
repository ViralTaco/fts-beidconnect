# GitLab CI pipeline

[.gitlab-ci.yml](.gitlab-ci.yml) builds installable Linux packages of
`beidconnect` (source in [common](common), packaging metadata in
[linux](linux)/[debian](debian)) for every commit pushed, across a wide
matrix of Linux distributions and architectures. This document explains
the shape of that pipeline in terms of *which distro families* it targets
— deliberately without listing the specific distro versions/releases
configured today, since those are just data in the YAML and are expected
to be added/retired over time without this document needing an update.

## Pipeline stages

1. **`source`** — a single `srpm` job builds one source RPM
   (`beidconnect-<version>.src.rpm`) from a `git archive` of the commit
   being built, with the version derived from `git describe --tag`. This
   source package is the shared starting point for every RPM-based distro
   build in the next stage.
   The Fedora repo files are pointed at a single mirror, so the host `dnf`
   installs here and in the Fedora/CentOS jobs go through
   [linux/dnf-retry.sh](linux/dnf-retry.sh). It clears the metadata and
   retries when a mirror sync or a stale proxy cache serves mismatching
   repodata, and still fails the job if every attempt fails.
2. **`binary`** — many jobs run in parallel, each producing a package for
   one specific distribution, release and CPU architecture (typically
   both a 64-bit and a 32-bit build per release). This is the stage
   described in detail below.
3. **`allbinaries`** — two final jobs that collect the artifacts
   produced by every `binary` job into longer-lived bundles: `allbinaries`
   (everything to publish) and `alldebug` (the debug-symbol packages).
   They don't build anything themselves.

Artifacts hold only what is needed to publish the repositories described
in [linux/README.repositories.md](linux/README.repositories.md): the
source RPM and `version`/`date` files, the binary RPMs per target, and,
for Debian/Ubuntu, each `.changes` file plus the files it lists (`.deb`,
`.buildinfo`, source for the i386 job). Build logs, per-target copies of
the source RPM and the separate source tarball are not kept; build output
is in the job logs.

Debug-symbol packages are kept but not published: they go to
`products/debug/` (RPM `debuginfo`/`debugsource` in
`products/debug/<dist>-<ver>-<arch>/`, Debian/Ubuntu `-dbgsym` `.deb`/
`.ddeb` in `products/debug/deb/<codename>/<arch>/`), so they can be used
to analyse crashes of a released build. For Debian/Ubuntu,
[linux/split-dbgsym.sh](linux/split-dbgsym.sh) also removes them from the
`.changes` file, so `reprepro processincoming` does not look for them.
Do not copy `products/debug` into `rpmrep` or `reprepro/incoming`.

The `allbinaries` artifact (`beidconnect-linux-<commit>`) is the one to
download for a release: it holds all of the above except `products/debug`,
plus a `SHA256SUMS` file. The debug packages are in the separate
`alldebug` artifact (`beidconnect-linux-debug-<commit>`, with its own
`products/debug/SHA256SUMS`): they are most of the total size, and keeping
them apart keeps each artifact under the instance's maximum artifacts
size. Both are only produced when every build job succeeded.

## Distro families built in the `binary` stage

Every job in this stage is one YAML entry that extends a shared template
(a `.build:*`/`.build-suse-base*` anchor) with the variables for one
specific release/architecture. The distro *families* covered by those
templates are:

* **Fedora** — RPM package, rebuilt from the shared source RPM using
  `mock` inside a Fedora container image.
* **CentOS Stream** — RPM package, built the exact same way as Fedora
  (it reuses the same `mock`-based template), just targeting a CentOS
  Stream release/mock configuration instead of a Fedora one.
* **openSUSE (Leap)** — RPM package, also rebuilt from the shared source
  RPM, but using the openSUSE Build Service's `build` tool inside an
  openSUSE Tumbleweed container rather than `mock`.
* **Debian** — `.deb` package, built with `sbuild` inside a
  `debootstrap`-created chroot. Unlike the RPM distros, these jobs don't
  consume the source RPM's contents directly — they only need the
  version string out of it — because the Debian packaging metadata
  (changelog, etc.) is generated on the fly for the target release by
  [linux/deb-cl.pl](linux/deb-cl.pl) rather than being hand-maintained
  per release.
* **Ubuntu** — `.deb` package, built with the exact same
  `sbuild`/`debootstrap`/`deb-cl.pl` approach as Debian, just pointed at
  Ubuntu's archives and release codenames instead of Debian's.

Debian and Ubuntu jobs can also produce packages for a CPU architecture
the runners don't have (currently arm64), by **cross-compiling** instead
of emulating it: `ARCH` names the package architecture, and the optional
`BUILD_ARCH` names the (native) chroot architecture. When the two differ,
the job runs `sbuild --build=$BUILD_ARCH --host=$ARCH`. Ubuntu serves
non-x86 architectures from a separate archive (`ports.ubuntu.com`), set
with the optional `HOST_MIRROR`;
[linux/sbuild-cross-sources.sh](linux/sbuild-cross-sources.sh) wires it
into the chroot's APT sources. RPM-family jobs have no equivalent, since
neither `mock` nor openSUSE's `build` tool cross-compiles.

The Debian/Ubuntu archives are set once, in the top-level
`DEBIAN_MIRROR`, `UBUNTU_MIRROR` and `UBUNTU_PORTS_MIRROR` variables (a
nearby mirror for speed; it has no Ubuntu ports). The sbuild chroots use
`eatmydata` as command prefix, so installing build dependencies skips
`fsync`, and host packages are installed with `--no-install-recommends`.
The jobs lower the open-files limit to 65536: with the much higher
container default, older apt versions spend tens of minutes closing file
descriptors in `sbuild-createchroot`'s chroot update. sbuild writes into
its own empty `sbuild-out` directory, because the runner's parent build
directory keeps the results of earlier jobs. The Debian source package is
built from the job's working tree, so `.git`, the downloaded `products`,
`sbuild-out` and the names in the top-level `DEB_SOURCE_EXCLUDE` variable
(CI and AI-agent files, Windows/macOS/browser-extension code) are excluded
from it (`dpkg-source -I`). The source package is built by the i386 job
of each release and published by reprepro (`reprepro copysrc` relies on
it). A target whose
archive lacks `libeatmydata1` sets `NO_EATMYDATA` (Ubuntu 22.04 i386).

All of the RPM-family jobs (Fedora, CentOS Stream, openSUSE) depend on
the single source RPM built in the `source` stage; none of them rebuild
from source independently, so a change to `common/` or the RPM spec only
has to be reflected once.

`systemd-sysusers` from current Fedora and Tumbleweed images does not
work on every runner. So the Fedora/CentOS template points rpm's
`%__systemd_sysusers` at rpm's own `sysusers.sh`. The openSUSE template
doesn't install the build dependencies in the outer container, because
`build` installs them in its own build root.

## Why versions aren't listed here

Each `binary`-stage job is just a short YAML stanza — a distro family
template plus a handful of variables (e.g. a Fedora release number and
architecture, a Debian/Ubuntu codename and mirror, an openSUSE repo URL
and version tag). Adding support for a new release of an already-covered
family (say, the next Fedora or Ubuntu release) is purely a matter of
adding one more such stanza to [.gitlab-ci.yml](.gitlab-ci.yml) referencing
an existing template — it doesn't introduce a new distro family or change
anything described above. Look at the `build:*` job list in
[.gitlab-ci.yml](.gitlab-ci.yml) directly for the current set of
versions/architectures actually being built.

## Related documentation

* [common/README.md](common/README.md) — the shared C++ source these
  packages are built from.
* [linux/README.repositories.md](linux/README.repositories.md) — how to
  publish the packages these CI jobs produce into actual Debian/Fedora/
  Suse-style repositories for end users (a separate, downstream concern
  from building them here).
