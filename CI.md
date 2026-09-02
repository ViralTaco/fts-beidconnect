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
2. **`binary`** — many jobs run in parallel, each producing a package for
   one specific distribution, release and CPU architecture (typically
   both a 64-bit and a 32-bit build per release). This is the stage
   described in detail below.
3. **`allbinaries`** — a final job that collects the artifacts produced
   by every `binary` job into one longer-lived artifact bundle. It
   doesn't build anything itself.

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

All of the RPM-family jobs (Fedora, CentOS Stream, openSUSE) depend on
the single source RPM built in the `source` stage; none of them rebuild
from source independently, so a change to `common/` or the RPM spec only
has to be reflected once.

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
