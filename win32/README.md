# BeIDConnect — Windows build

This folder builds the Windows version of the `beidconnect` native
application (shared source in [../common](../common)) into `beidconnect.exe`
(x86 and x64) and packages it into the MSI installers used to deploy it.

## Building: `make.ps1`

```powershell
.\make.ps1 [nmake target] [-Mode Prod|Debug]
```

(If script execution is blocked: `powershell -ExecutionPolicy Bypass -File .\make.ps1 ...`.)

`make.ps1` is a thin wrapper that first makes sure a Visual Studio compiler
toolchain is on the `PATH`, then hands off to `nmake` (using [Makefile](Makefile))
for the actual build:

1. If a Visual Studio developer environment is already active
   (`$env:WindowsSdkDir` is set), it skips straight to the next step.
2. Otherwise it probes, **in this order**, for an installed Visual Studio
   and loads that edition's `VsDevCmd.bat` environment into the current
   PowerShell session:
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
3. For the targets that sign (`all`/default, `pkg`, `pkgadmin`) it shows
   the Visual Studio installation and project folder that will be used,
   then asks `Build mode: [P]rod / [D]ebug`:
   * **Debug** (default, Enter / `D`) signs with the self-signed test
     certificate `bosa_self_signed_test_cert.pfx` (create it once with
     [create_test_self_signed_cert.ps1](create_test_self_signed_cert.ps1)).
   * **Prod** (`P`) passes `PRODUCTION=1` to `nmake` to sign with the
     official BOSA certificate.

   Before building, it checks that the chosen certificate is available
   (debug: the `.pfx` exists and opens with its password; prod: a valid
   code-signing certificate matching the Makefile's `/n` subject is in
   `Cert:\CurrentUser\My`, where `signtool` looks). If not, it prints a
   message and stops. See [Signing](#signing). `-Mode Prod` /
   `-Mode Debug` skip the question (e.g. for CI).
4. It then runs `nmake <target>`, forwarding the target you passed
   (e.g. `.\make.ps1`, `.\make.ps1 pkg`, `.\make.ps1 clean`,
   `.\make.ps1 test` — see the targets in [Makefile](Makefile)).

The main targets in [Makefile](Makefile):

* `binaries` — builds `beidconnect.exe` for `Release`/`ReleaseAdmin`,
  `Win32`/`x64`, via `msbuild` against the detected solution.
* `pkg` (the default, via `all`) — builds the binaries, code-signs them
  (see [Signing](#signing) below), then uses the WiX Toolset
  (`candle`/`light`) to produce the localized MSI installers
  (`beidconnect_<version>[_x64][_nl|_fr|_de].msi`) and signs those too.
* `pkgadmin` — builds `beidconnect_admin_<version>.msi` (x86) and
  `beidconnect_admin_x64_<version>.msi` (x64), a separate installer
  package (see `beidconnect_admin.wxs`).
* `pkg-unsigned` — same as `pkg` but skips code signing, for a quick local
  MSI without needing any signing certificate at all.
* `clean` — removes built binaries, `.wixobj`/`.wixpdb`/`.msi` output.
  To remove only the packages (`*.msi` and `*.wixpdb`, prod and
  `NOT_FOR_PROD_`) without touching the binaries, run
  [cleanup_make.ps1](cleanup_make.ps1) (`-WhatIf` lists them first).
* `test` — runs `../test/test.py`.
* `install` / `installadmin` / `installadmin-x64` — silently installs the
  produced MSI via `msiexec`, logging to
  `install.log`/`installadmin.log`/`installadmin_x64.log`.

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
  `.msi`, pulling in the `WixUIExtension` (the `WixUI_Minimal`
  dialog set, plus the license RTF/dialog bitmap under
  [install](install)) — it ships as part of a normal WiX install, no
  separate download needed.

`pkg` runs this pair once per language/architecture combination to
produce the localized `beidconnect_<version>[_x64][_nl|_fr|_de].msi`
files; `pkgadmin` runs it once per architecture (`-arch x86` / `-arch x64`)
for the admin MSIs.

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
built by the `pkg`/`pkgadmin` targets. Which certificate it uses is
chosen by the `PRODUCTION` nmake macro — `make.ps1` sets it from the
build mode you choose (default: debug):

```
!IF "$(PRODUCTION)"=="1"
SIGN = signtool sign /v /n "<official BOSA code-signing certificate subject>" /fd SHA256 /tr http://rfc3161timestamp.globalsign.com/advanced /td SHA256
!ELSE
SIGN = signtool sign /fd SHA256 /a /f bosa_self_signed_test_cert.pfx /p bosa
!ENDIF
```

When calling `nmake` directly: `nmake PRODUCTION=1 pkg` for prod,
`nmake pkg` for debug (run `.\create_test_self_signed_cert.ps1` once first).

Every MSI built without `PRODUCTION=1` (debug and `pkg-unsigned`) gets the
`NOT_FOR_PROD_` prefix, e.g. `NOT_FOR_PROD_beidconnect_x64_<version>.msi`,
so a test build can't be mistaken for a release. The `install*` targets
follow the same rule, so they install the debug MSIs unless `PRODUCTION=1`
is passed.

* **Prod — official release signing** (`PRODUCTION=1`) uses
  `signtool` with `/n "<certificate subject>"` to select the real BOSA
  code-signing certificate by subject name from the machine's certificate
  store (so it only works on a machine that has that certificate
  installed, e.g. from a hardware token/HSM or the official signing
  pipeline), plus an RFC 3161 timestamp so the signature stays valid after
  the certificate itself expires. This is what produces the
  binaries/installers that are actually distributed to end users.
* **Debug — self-signed test signing** (the default) points
  `signtool` at the self-signed `bosa_self_signed_test_cert.pfx` in this
  folder (password `bosa`), instead of the certificate store. Use this when
  building locally without access to the real BOSA certificate — the
  resulting exe/MSI will be signed, but with a certificate Windows does
  not trust by default, so it is only meant for local debugging (you will
  still get a SmartScreen/"unknown publisher" warning unless you also
  trust that test certificate on the test machine). Alternatively, use
  `.\make.ps1 pkg-unsigned` to skip signing altogether for a quick local
  build.

### Generating a self-signed test certificate

A debug build stops with a message if the `.pfx` is missing. Create it with:

```powershell
.\create_test_self_signed_cert.ps1          # creates bosa_self_signed_test_cert.pfx if missing
.\create_test_self_signed_cert.ps1 -Force   # regenerates it
```

[create_test_self_signed_cert.ps1](create_test_self_signed_cert.ps1) creates a code-signing certificate
in the current user's store (no admin rights needed), exports it (private
key included) to `bosa_self_signed_test_cert.pfx` in this folder with the
password `bosa` — exactly what the debug `SIGN` line expects — then
removes it from the store. The `.pfx` is ignored by git (`*.pfx` in
[.gitignore](../.gitignore)). Since this certificate isn't
issued by a trusted CA, Windows will still flag anything signed with it
as untrusted unless you also import it into the test machine's Trusted
Root/Trusted Publishers store — treat it purely as a local convenience to
get past `signtool`, not as a way to produce a trusted-looking installer.

#### Creating and installing it manually

If you prefer to create the certificate yourself and keep it installed in
the machine certificate store, run this in an elevated PowerShell from this
folder (the file name and password must stay as below, since the debug
`SIGN` line in [Makefile](Makefile) expects them):

```powershell
$cert = New-SelfSignedCertificate -DnsName bosa.be -CertStoreLocation cert:\LocalMachine\My -Type CodeSigning -FriendlyName "BoSa Test Self Signed Code Signing" -Subject "BoSa Test Self Signed Code Signing"
$pwd = ConvertTo-SecureString -String "bosa" -Force -AsPlainText
Export-PfxCertificate -Cert $cert -FilePath bosa_self_signed_test_cert.pfx -Password $pwd
```

This creates a code-signing certificate in `cert:\LocalMachine\My` (where
it stays) and exports it, private key included, to
`bosa_self_signed_test_cert.pfx` protected with the password `bosa`.

To make a test machine trust files signed with it (no more "unknown
publisher" warning), import the certificate into the Trusted Root and
Trusted Publishers stores of that machine (elevated PowerShell). Only the
public part (`.cer`) is imported there, not the private key — this works
with a `.pfx` made either by hand or by `create_test_self_signed_cert.ps1`:

```powershell
$pfx = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new("$PWD\bosa_self_signed_test_cert.pfx", "bosa")
Export-Certificate -Cert $pfx -FilePath bosa_self_signed_test_cert.cer
Import-Certificate -FilePath bosa_self_signed_test_cert.cer -CertStoreLocation cert:\LocalMachine\Root
Import-Certificate -FilePath bosa_self_signed_test_cert.cer -CertStoreLocation cert:\LocalMachine\TrustedPublisher
```

Only do this on test machines, and remove the certificate from those
stores (`certlm.msc`) when you no longer need it.

## Admin installation vs. user-mode installation

`pkg` and `pkgadmin` don't just build two differently-named MSIs from the
same source — [beidconnect.wxs](beidconnect.wxs) and
[beidconnect_admin.wxs](beidconnect_admin.wxs) describe two genuinely
different install modes:

| | User mode (`beidconnect.wxs`, `pkg`) | Admin mode (`beidconnect_admin.wxs`, `pkgadmin`) |
|---|---|---|
| Output | `beidconnect_<version>[_x64][_nl\|_fr\|_de].msi` | `beidconnect_admin[_x64]_<version>.msi` |
| `InstallScope` | `perUser` | `perMachine` |
| `InstallPrivileges` | `limited` — no admin rights needed | `elevated` — requires an administrator |
| Install location | `%LOCALAPPDATA%\BOSA\BeIDConnect` | `Program Files (x86)\BOSA\beidconnect` (x86) / `Program Files\BOSA\beidconnect` (x64) |
| Native messaging / extension registry keys | `HKCU` (current user only) | `HKLM` (all users on the machine). x86: all keys in `WOW6432Node`. x64: all keys in both the 64-bit view and `WOW6432Node` (Chrome reads the extension key from `WOW6432Node` only, and 32-bit browsers may read native messaging from `WOW6432Node` only) |
| Binary built from | `Release` configuration | `ReleaseAdmin` configuration |
| Architectures produced | x86 and x64 | x86 and x64 |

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
the same one `make.ps1` would have picked automatically — directly in
Visual Studio to edit, build and debug `beidconnect.exe` without going
through `make.ps1`/`nmake` at all. Each solution exposes the same
configurations for both `Win32` and `x64`:

* `Debug` — unoptimized, for stepping through the code in the debugger.
* `Release` — the configuration `make.ps1`/`Makefile` build for normal
  distribution.
* `ReleaseAdmin` — the variant packaged into the admin installer
  (`pkgadmin`/`beidconnect_admin.wxs`).

Building from within Visual Studio only produces `beidconnect.exe` (and,
for `Release`/`ReleaseAdmin`, is not signed); the MSI packaging and code
signing steps above are only performed by the `Makefile` targets.

## Manually installing/uninstalling a built MSI

To install or uninstall a given MSI directly (e.g. one built with
`.\make.ps1 pkg-unsigned`) with a verbose log for troubleshooting:

```
msiexec /i beidconnect_x64_<version>.msi /l*v beidconnectinstalllogfile.txt
msiexec /x beidconnect_x64_<version>.msi /l*v beidconnectuninstalllogfile.txt
```
