# BeIDConnect — Windows build

This folder builds the Windows version of the `beidconnect` native
application (shared source in [../common](../common)) into `beidconnect.exe`
(x86 and x64) and packages it into the MSI installers used to deploy it.

## Building: `make.bat`

```
make.bat [nmake target]
```

`make.bat` is a thin wrapper that first makes sure a Visual Studio compiler
toolchain is on the `PATH`, then hands off to `nmake` (using [Makefile](Makefile))
for the actual build:

1. If a Visual Studio developer environment is already active
   (`%WindowsSdkDir%` is set), it skips straight to the build step.
2. Otherwise it probes, **in this order**, for an installed Visual Studio
   and calls that edition's `VsDevCmd.bat` to set up the compiler
   environment for the current shell:
   * Visual Studio "18" (2026) Professional
   * Visual Studio 2022 Professional
   * Visual Studio 2022 Community
   * Visual Studio 2019 Professional
   * Visual Studio 2019 Community
   * Visual Studio 2019 Build Tools

   Whichever one is found first sets `BEIDCONNECT_VS_PROJECTPATH` to the
   matching project folder ([VS_2026](VS_2026), [VS_2022](VS_2022) or
   [VS_2019](VS_2019)) — this is how the same `Makefile` knows which
   `.sln`/`.vcxproj` to build without you having to specify it, and why
   there is one project folder per supported Visual Studio version rather
   than a single shared one.
3. It then runs `nmake %1`, forwarding whatever argument you passed to
   `make.bat` straight through as the `nmake` target (e.g. `make.bat`,
   `make.bat pkg`, `make.bat clean`, `make.bat test` — see the targets in
   [Makefile](Makefile)).

The main targets in [Makefile](Makefile):

* `binaries` — builds `beidconnect.exe` for `Release`/`ReleaseAdmin`,
  `Win32`/`x64`, via `msbuild` against the detected solution.
* `pkg` (the default, via `all`) — builds the binaries, code-signs them
  (see [Signing](#signing) below), then uses the WiX Toolset
  (`candle`/`light`) to produce the localized MSI installers
  (`beidconnect_<version>[_x64][_nl|_fr|_de].msi`) and signs those too.
* `pkgadmin` — builds `beidconnect_admin_<version>.msi`, a separate
  installer package (see `beidconnect_admin.wxs`).
* `pkg-unsigned` — same as `pkg` but skips code signing, for a quick local
  MSI without needing any signing certificate at all.
* `clean` — removes built binaries, `.wixobj`/`.wixpdb`/`.msi` output.
* `test` — runs `../test/test.py`.
* `install` / `installadmin` — silently installs the produced MSI via
  `msiexec`, logging to `install.log`/`installadmin.log`.

## WiX Toolset (MSI packaging)

An MSI is a binary database format — it can't be produced by just zipping
up a folder, it has to be compiled. [beidconnect.wxs](beidconnect.wxs)
and [beidconnect_admin.wxs](beidconnect_admin.wxs) are the XML source
that declaratively describes each installer (files, registry keys,
directories, the `-setup` custom action, the UI — everything compared in
[Admin installation vs. user-mode installation](#admin-installation-vs-user-mode-installation)
below), and the **WiX Toolset** is what turns that XML into the actual
`.msi` files. It's the standard (Microsoft-originated, now
[open-source](https://wixtoolset.org/)) way to author Windows Installer
packages from source instead of clicking through a GUI installer-builder.

[Makefile](Makefile) drives it as a classic compiler/linker pair, once
per `.wxs` file per architecture:

* **`candle.exe`** compiles a `.wxs` source file into a `.wixobj` object
  file — e.g. `candle.exe beidconnect.wxs -dPlatform=x64 -dVERSION=...`
  (the `-d` flags pass in preprocessor variables like the target platform
  and version, referenced as `$(var.Platform)` etc. inside the `.wxs`).
* **`light.exe`** links one or more `.wixobj` files into the final
  `.msi`, pulling in the `WixUtilExtension` (used for the
  `<util:CloseApplication>` element that prompts to close Internet
  Explorer during install) and `WixUIExtension` (the `WixUI_Minimal`
  dialog set, plus the license RTF/dialog bitmap under
  [install](install)) — both ship as part of a normal WiX install, no
  separate download needed.

`pkg` runs this pair once per language/architecture combination to
produce the localized `beidconnect_<version>[_x64][_nl|_fr|_de].msi`
files; `pkgadmin` does the same for the single admin MSI.

**Version and install location matter here**: [Makefile](Makefile) hard-codes
```
WIX = C:\Program Files (x86)\WiX Toolset v3.14
```
and looks for `candle.exe`/`light.exe` under `$(WIX)\bin`. You need the
**classic WiX Toolset v3.x line** installed at that exact path — download
it from the [WiX Toolset releases](https://wixtoolset.org/docs/wix3/) (or
its GitHub releases) and install version 3.14. The newer WiX v4/v5 (the
.NET-tool `wix.exe` CLI with a different project format and command
surface entirely) is **not** a drop-in replacement here — `beidconnect.wxs`
and this Makefile target `candle`/`light` specifically, so installing a
v4/v5 toolset instead won't be found at `$(WIX)\bin` and wouldn't work
even if the path were adjusted, without rewriting the `.wxs`/Makefile
build steps for the newer CLI. If your WiX v3.14 is installed somewhere
else, update the `WIX` variable in [Makefile](Makefile) to match.

## Signing

Code signing is centralized in one `SIGN` macro at the top of
[Makefile](Makefile), applied to both `beidconnect.exe` and every MSI
built by the `pkg`/`pkgadmin` targets. There are two definitions of it in
the file, and only one is active (uncommented) at a time:

```
SIGN = signtool sign /v /n "<official BOSA code-signing certificate subject>" /fd SHA256 /tr http://rfc3161timestamp.globalsign.com/advanced /td SHA256
#SIGN = signtool sign /fd SHA256 /a /f <path-to-self-signed-test-cert.pfx> /p <password>
```

* **Official release signing** (the line that is active by default) uses
  `signtool` with `/n "<certificate subject>"` to select the real BOSA
  code-signing certificate by subject name from the machine's certificate
  store (so it only works on a machine that has that certificate
  installed, e.g. from a hardware token/HSM or the official signing
  pipeline), plus an RFC 3161 timestamp so the signature stays valid after
  the certificate itself expires. This is what produces the
  binaries/installers that are actually distributed to end users.
* **Local/self-signed test signing** (the commented-out line) points
  `signtool` at a self-signed `.pfx` test certificate on disk instead of
  the certificate store. Swap which line is commented to use this when
  building locally without access to the real BOSA certificate — the
  resulting exe/MSI will be signed, but with a certificate Windows does
  not trust by default, so it is only meant for local debugging (you will
  still get a SmartScreen/"unknown publisher" warning unless you also
  trust that test certificate on the test machine). Alternatively, use
  `make.bat pkg-unsigned` to skip signing altogether for a quick local
  build.

### Generating a self-signed test certificate

If you don't already have the `.pfx` referenced by the commented-out
`SIGN` line, create one with PowerShell (run elevated, since it installs
into the local machine certificate store):

```powershell
$cert = New-SelfSignedCertificate -DnsName bosa.be -CertStoreLocation cert:\LocalMachine\My -type CodeSigning -FriendlyName "BoSa Test Self Signed Code Signing" -Subject "BoSa Test Self Signed Code Signing"
$pwd = ConvertTo-SecureString -String "bosa" -Force -AsPlainText
Export-PfxCertificate -cert $cert -FilePath bosa_self_signed_test_cert.pfx -Password $pwd
```

This creates a code-signing certificate in `cert:\LocalMachine\My` and
exports it (private key included) to `bosa_self_signed_test_cert.pfx`,
protected with the password used in the `/p` argument of the `SIGN` line
above (`bosa` here). Point the commented-out `SIGN` line's `/f` at this
file's path and uncomment it (commenting out the official-signing line
instead) to sign local builds with it. Since this certificate isn't
issued by a trusted CA, Windows will still flag anything signed with it
as untrusted unless you also import it into the test machine's Trusted
Root/Trusted Publishers store — treat it purely as a local convenience to
get past `signtool`, not as a way to produce a trusted-looking installer.

## Admin installation vs. user-mode installation

`pkg` and `pkgadmin` don't just build two differently-named MSIs from the
same source — [beidconnect.wxs](beidconnect.wxs) and
[beidconnect_admin.wxs](beidconnect_admin.wxs) describe two genuinely
different install modes:

| | User mode (`beidconnect.wxs`, `pkg`) | Admin mode (`beidconnect_admin.wxs`, `pkgadmin`) |
|---|---|---|
| Output | `beidconnect_<version>[_x64][_nl\|_fr\|_de].msi` | `beidconnect_admin_<version>.msi` |
| `InstallScope` | `perUser` | `perMachine` |
| `InstallPrivileges` | `limited` — no admin rights needed | `elevated` — requires an administrator |
| Install location | `%LOCALAPPDATA%\BOSA\BeIDConnect` | `Program Files\BOSA\beidconnect` |
| Native messaging / extension registry keys | `HKCU` (current user only) | `HKLM` (all users on the machine) |
| Binary built from | `Release` configuration | `ReleaseAdmin` configuration |
| Architectures produced | x86 and x64 | x86 only |

Both installers register the same three things — a Chrome Web Store
force-install policy for the BeIDConnect extension ID, and the native
messaging host manifests for Chrome/Edge and Firefox — the only
difference is which registry hive they're written to, which is what
determines whether the registration is visible to just the installing
user or to every user of the machine. Both also run the same `-setup`
custom action on `beidconnect.exe` after install to generate the
`chrome.json`/`firefox.json` native messaging manifest files pointing at
the installed executable.

The two are **independent MSI products** — user mode and admin mode use
different `UpgradeCode` GUIDs, so installing one is not recognized as an
upgrade of the other. Switching a machine from one mode to the other
means uninstalling the previous one rather than relying on MSI's
major-upgrade handling.

* **User mode** is meant for an end user installing BeIDConnect on their
  own machine/profile without needing admin credentials — the extension
  and native messaging host only become usable for that one Windows user
  account. This is the default MSI most end users of DSS/IDP services are
  given, and what `install`/`INSTALL_PRODUCT` in [Makefile](Makefile)
  installs.
* **Admin mode** is what you need whenever the end user cannot (or
  should not) install software with their own account — most commonly a
  corporate/government-managed PC where the user is **not a local
  administrator**. Because the user-mode MSI needs no elevation but only
  registers itself for that one `HKCU`, it's of no use there: the
  install has to be done once, machine-wide, by something that *does*
  have elevated rights on the machine. That's either an IT admin
  installing it directly, or — the far more common case in that
  scenario — a corporate device-management tool such as **Intune**
  (or GPO/SCCM) pushing `beidconnect_admin_<version>.msi` as a
  machine-targeted app/deployment, running with system privileges even
  though the logged-in user has none. Once installed under `HKLM` this
  way, every user profile on that machine — including non-admin ones —
  can use the extension without ever needing to run an installer or
  have elevated rights themselves. This is what `installadmin`/
  `INSTALL_ADMIN_PRODUCT` in [Makefile](Makefile) installs.

## Opening the project in Visual Studio

Each supported Visual Studio version has its own solution/project folder,
generated/maintained separately because project file formats and toolsets
differ between versions:

* [VS_2019/beidconnect.sln](VS_2019/beidconnect.sln) — Visual Studio 2019
* [VS_2022/beidconnect.sln](VS_2022/beidconnect.sln) — Visual Studio 2022
* [VS_2026/beidconnect.sln](VS_2026/beidconnect.sln) — Visual Studio 2026 ("18")

Open the `.sln` matching the Visual Studio version you have installed —
the same one `make.bat` would have picked automatically — directly in
Visual Studio to edit, build and debug `beidconnect.exe` without going
through `make.bat`/`nmake` at all. Each solution exposes the same
configurations for both `Win32` and `x64`:

* `Debug` — unoptimized, for stepping through the code in the debugger.
* `Release` — the configuration `make.bat`/`Makefile` build for normal
  distribution.
* `ReleaseAdmin` — the variant packaged into the admin installer
  (`pkgadmin`/`beidconnect_admin.wxs`).

Building from within Visual Studio only produces `beidconnect.exe` (and,
for `Release`/`ReleaseAdmin`, is not signed); the MSI packaging and code
signing steps above are only performed by the `Makefile` targets.

## Manually installing/uninstalling a built MSI

To install or uninstall a given MSI directly (e.g. one built with
`make.bat pkg-unsigned`) with a verbose log for troubleshooting:

```
msiexec /i beidconnect_x64_<version>.msi /l*v beidconnectinstalllogfile.txt
msiexec /x beidconnect_x64_<version>.msi /l*v beidconnectuninstalllogfile.txt
```
