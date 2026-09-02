# Versioning / release checklist

See [README.md](README.md) for what BeIDConnect is and how its pieces
fit together — this file only tracks *where the version number lives*,
so a new release doesn't miss a spot.

There is no single source of truth for the version — each build system
(Windows/`nmake`, macOS/Xcode+`make`, the Safari extension's Xcode
project) reads its own copy of `X.Y` (major.minor), so a release has to
update all of them by hand, in the same commit, to the same `X.Y`.

A new BeIDConnect release should update the version in the following
files:

## [`common\general.h`](common/general.h)

```c
#define BEIDCONNECT_VERSION	"X.Y"
```

The version reported by `beidconnect -version` and embedded in every
native messaging response — see
[common/README.md](common/README.md#logging).

## [`macos\makefile`](macos/makefile)

```
VERSION = X.Y
```

Used to name the built `.pkg`/`.dmg` (`beidconnect_X.Y.dmg`) — see
[macos/README.md](macos/README.md#building-makefile).

## [`macos\BeIDConnect.xcodeproj\project.pbxproj`](macos/BeIDConnect.xcodeproj/project.pbxproj)

```
MARKETING_VERSION = X.Y;
```

**This key appears once per build configuration** (Debug/Release, and
any others) — search for every `MARKETING_VERSION` occurrence in the
file and update all of them, not just the first match. See
[Current status](#current-status) below — this file is the one place
that's actually out of sync right now.

## [`SafariAppExtension\makefile`](SafariAppExtension/makefile)

```
VERSION = X.Y
```

Used to name the built `.pkg`/`.dmg` — see
[SafariAppExtension/README.md](SafariAppExtension/README.md#building-makefile).

## [`SafariAppExtension\BeIDConnect.xcodeproj\project.pbxproj`](SafariAppExtension/BeIDConnect.xcodeproj/project.pbxproj)

```
MARKETING_VERSION = X.Y;
```

Same caveat as the macOS project: this appears **four times** in this
file (container app and extension, each with its own build
configurations) — update every occurrence.

## [`win32\Makefile`](win32/Makefile)

```
MAJOR_VERSION=X
MINOR_VERSION=Y
```

Drives the MSI file names (`beidconnect_X.Y[...].msi`) and is passed
into `msbuild` as `MAJOR_VERSION`/`MINOR_VERSION` properties — see
[win32/README.md](win32/README.md#building-makebat).

## [`win32\VS_2019\Resource.rc`](win32/VS_2019/Resource.rc)

```
FILEVERSION X,Y,0,0
PRODUCTVERSION X,Y,0,0
...
VALUE "FileVersion", "X.Y.0.0"
VALUE "ProductVersion", "X.Y.0.0"
```

Note the two different formats in the same file: `FILEVERSION`/
`PRODUCTVERSION` near the top use comma-separated numbers, while the
`VALUE "FileVersion"/"ProductVersion"` strings further down use
dot-separated text — both need updating.

**Also update the identical `Resource.rc` under the other supported
Visual Studio versions** — each has its own copy of this file (see
[win32/README.md](win32/README.md#opening-the-project-in-visual-studio)),
and only updating `VS_2019`'s leaves `beidconnect.exe` reporting the old
version when built from the others:

* [win32/VS_2022/Resource.rc](win32/VS_2022/Resource.rc)
* [win32/VS_2026/Resource.rc](win32/VS_2026/Resource.rc)
