# BeIDConnect — macOS build

This folder builds the macOS version of the `beidconnect` native
application (shared source in [../common](../common)) and packages it as
a signed, notarized `.pkg`/`.dmg` for Chrome, Edge and Firefox to talk to
over native messaging — exactly the same role as the
[Windows build](../win32/README.md), just built and packaged with Apple's
own tools instead of Visual Studio/WiX. (The Safari-specific build, which
works differently, lives in [../SafariAppExtension](../SafariAppExtension).)

[BeIDConnect.xcodeproj](BeIDConnect.xcodeproj) compiles `common`'s
`main.cpp` unmodified — there is no macOS-specific entry point, the same
request-handling/native-messaging loop described in
[../common/README.md](../common/README.md) runs as-is here.

## Building: `makefile`

```
make            # build everything (binary, both pkgs, the dmg)
make notarise   # submit the built dmg to Apple for notarization
make staple     # staple the notarization ticket to the dmg
make clean
```

The default `all` target chains together several Apple packaging tools:

1. **`xcodebuild install`** builds `BeIDConnect.xcodeproj` (Release), then
   the binary is `codesign`ed with `--options=runtime` (hardened runtime,
   required for notarization) using the **Developer ID Application**
   certificate.
2. **`pkgbuild`** wraps that signed binary plus the
   [install/scripts](install/scripts) (`preinstall`/`postinstall`, see
   below) into a "component" package
   (`install/deps/beidconnectComponent.pkg`), described by
   [install/beidconnectComponent.plist](install/beidconnectComponent.plist).
   A second, payload-less component package is built the same way from
   [install/uninstallscripts](install/uninstallscripts) for uninstalling.
3. **`productbuild`** wraps each component package, together with the
   license/readme resources in
   [install/install_resources](install/install_resources)/
   [install/uninstall_resources](install/uninstall_resources), into the
   user-facing install and uninstall `.pkg`s described by
   [install/distribution.plist](install/distribution.plist)/
   [install/uninstalldistribution.plist](install/uninstalldistribution.plist)
   — this is what actually asks the user to accept the license and click
   through the install/uninstall UI. These are signed with the
   **Developer ID Installer** certificate (a different certificate type
   than the one used for the binary — see [Signing](#signing)).
4. **`hdiutil`** packages both `.pkg`s plus the top-level README/LICENSE
   HTML into a single `.dmg` disk image, which is itself `codesign`ed
   (with the Application certificate) as one last integrity signature
   around the whole disk image.

Two helper targets regenerate the plist templates above after the app's
files/entitlements change: `make compfiles` (regenerates
`beidconnectComponent.plist.new` from the built binaries via
`pkgbuild --analyze`) and `make distfiles` (regenerates
`distribution.plist.new`/`uninstalldistribution.plist.new` via
`productbuild --synthesize`) — you're expected to hand-edit the `.new`
file into place rather than use it directly.

## Install scripts

* **`install/scripts/preinstall`** (runs before laying down the new
  install) removes any previous `~/Applications/BeIDConnect`, the
  per-browser `be.bosa.beidconnect.json` native messaging manifests, and
  forgets the old `pkgutil` receipt — so re-installing/upgrading starts
  from a clean slate.
* **`install/scripts/postinstall`** (runs after the binary is copied)
  runs `beidconnect -setup` to generate the `be.bosa.beidconnect.json`
  native messaging manifests (Chrome and Firefox flavors) in a temporary
  folder, then copies them into the `NativeMessagingHosts` folder under
  `~/Library/Application Support/` of Google Chrome, Chrome Beta,
  Chromium, Microsoft Edge (Chrome flavor) and Firefox (Firefox flavor),
  creating the folders when missing. Each browser is best effort: a
  folder that cannot be created or written (e.g. `mkdir` refused with
  "Operation not permitted" by macOS privacy protection or security
  software) is logged and skipped. The script only fails when the
  manifests cannot be generated or could not be installed for any
  browser.
* **`install/uninstallscripts/postinstall`** is the script actually run
  by the separate, payload-less **uninstall** package — despite the
  `pkgbuild`-mandated filename `postinstall`, its job here is to remove
  `~/Applications/BeIDConnect`, every per-browser manifest, and forget
  the `pkgutil` receipt.

## Per-user install only — no admin/machine-wide package

Unlike the [Windows build](../win32/README.md#admin-installation-vs-user-mode-installation),
there is only **one** installer here, and it always installs into the
current user's own home folder: [install/distribution.plist](install/distribution.plist)
declares `enable_currentUserHome="true" enable_localSystem="false"`, and
the scripts above only ever touch `~/Applications` and
`~/Library/Application Support/...`. There is no macOS equivalent of the
Windows admin/`perMachine` MSI — on a shared Mac, every user account that
needs BeIDConnect has to run the installer themselves.

## Signing

Two different Apple certificate types are used, for two different kinds
of artifact, and macOS/Gatekeeper will reject the wrong type for either:

* **Developer ID Application** — signs the `beidconnect` binary itself
  (`codesign -f --options=runtime -s "Developer ID Application: ..."`)
  and, separately, the final `.dmg`.
* **Developer ID Installer** — signs the install/uninstall `.pkg`s
  (`productbuild --sign "Developer ID Installer: ..."`). This is
  required specifically for distributing a `.pkg` outside the Mac App
  Store; an Application certificate cannot be used here.

## Notarization

Since macOS Catalina, no app can run without either being notarized by
Apple or installed through the App Store — Gatekeeper will warn on (or
block) anything downloaded from the internet that isn't, even if it's
correctly signed. Notarizing means sending the app/bundle to Apple's
servers to be checked; conveniently, this only needs to be done **once,
on the built `.dmg`** — Apple steps hierarchically into the disk image and
notarizes every `.pkg`, component, and the `beidconnect` binary itself
inside it in that same pass. Notarization can also be (re-)run later
against an already-built/already-installed version if needed, not just
at the moment it's first packaged.

Notarizing has to be done by a registered Apple Developer (the same
identity used for signing) together with an **app-specific password**:

1. **One-time setup** — log into <https://appleid.apple.com/#!&page=signin>,
   go to Security, and generate an app-specific password (this requires
   two-factor authentication to be active on the account). This password
   can be used any time a tool (`altool`/`notarytool`) needs to
   authenticate, instead of your Apple ID password plus a 2FA prompt.
   Store it in the local keychain rather than putting it directly in a
   script, either via Keychain Access ("New Password Item…") or from the
   command line:

   ```
   # legacy altool
   xcrun altool --store-password-in-keychain-item "AC_PASSWORD" -u appleid@iCloud.com -p <app-specific-password>

   # current notarytool
   xcrun notarytool store-credentials --apple-id "name@example.com" --team-id "<team id>"
   ```

   `altool --list-providers -u appleid@iCloud.com -p "@keychain:AC_PASSWORD"`
   can be used to look up the provider short names/team IDs associated
   with a given Apple ID/password if you need them.

2. **Submit for notarization** — `make notarise` runs
   `xcrun notarytool submit <dmg> --keychain-profile "AC_PASSWORD" --wait`.
   (The older equivalent, kept here for reference since some environments
   still use it, was
   `xcrun altool --notarize-app --primary-bundle-id be.bosa.beidconnect --username appleid@iCloud.com --password "@keychain:AC_PASSWORD" --asc-provider BOSA --file beidconnect_<version>.dmg`,
   which returns a `RequestUUID` you can poll with
   `xcrun altool --notarization-info <RequestUUID> -u appleid@iCloud.com -p "@keychain:AC_PASSWORD"`,
   or list recent submissions with
   `xcrun altool --notarization-history 0 -u appleid@iCloud.com -p "@keychain:AC_PASSWORD" --asc-provider <provider>`.)
   Notarization can take up to half an hour or longer; the request's UUID
   (and the associated Apple ID email) can be used to look up its log
   online if something goes wrong.
3. **Staple the ticket** — `make staple` runs
   `xcrun stapler staple <dmg>`. Notarization produces a ticket telling
   Gatekeeper the app is notarized; once notarization succeeds, the next
   time *any* user runs the app on macOS 10.14+, Gatekeeper can find that
   ticket online — including users who had already downloaded it before
   notarization completed. Stapling attaches the ticket to the `.dmg`
   itself so Gatekeeper can still verify it even without a network
   connection.

Notarization and signing are complementary, not substitutes for each
other: **distributing outside the Mac App Store requires the packages to
be signed with a "Developer ID Installer" certificate** specifically (not
any other Mac/Apple installer certificate type) — a notarized `.dmg`
whose `.pkg`s were *not* signed that way will still make macOS show an
"unidentified source"/untrusted warning as soon as it's downloaded from
the internet, even though notarization itself reports success.

## Xcode project

There is a single [BeIDConnect.xcodeproj](BeIDConnect.xcodeproj) (no
per-Xcode-version project folders like the Windows build's
`VS_2019`/`VS_2022`/`VS_2026`) — open it directly to edit, build and debug
`beidconnect` without going through `make` at all. Building from Xcode
only produces the unsigned/unnotarized binary under `./Build/Release`;
the packaging, signing and notarization steps above are only performed by
the `makefile`.

## Known issue: macOS Sonoma `SCardControl()` bug (Apple's own CCID driver)

Starting with the macOS Sonoma betas, Apple's built-in CCID driver has a
bug where `SCardControl()` fails, which breaks anything that depends on
it — in particular secure PIN entry on pinpad readers (PIN
verification/modification commands sent directly to the reader's own
keypad). This is a bug in Apple's driver itself, not in `beidconnect` or
`common`'s PC/SC code — see
[this write-up](https://blog.apdu.fr/posts/2023/09/macos-sonoma-bug-scardcontrol-returns-scard_e_not_transacted/)
for the full details (it returns `SCARD_E_NOT_TRANSACTED`). Apple fixed
it in macOS Sonoma 14.3.

On an affected Sonoma version older than 14.3, the workaround is to force
the system to use the alternate/legacy CCID driver path instead of
Apple's own one:

```
sudo defaults write /Library/Preferences/com.apple.security.smartcard useIFDCCID -bool yes
```

The longer-term fix is to install a third-party CCID driver (1.5.2 or
later) instead of relying on Apple's bundled one. Either way, this is a
system-level/driver setting on the test or end-user machine, not
something `beidconnect`'s build or install scripts can work around on
their own.
