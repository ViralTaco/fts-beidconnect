# BeIDConnect

BeIDConnect lets a web page use a citizen's Belgian eID card — reading
identity data, authenticating, and creating a qualified electronic
signature — through the user's own browser and card reader. It's the
client-side component used by BOSA's DSS/IDP services (e.g.
`sign.belgium.be`) to talk to the eID card without the web page itself
needing any low-level smart card or PKCS#11 code.

It has two parts, on every platform except Safari (see below):

* A **browser extension** (Chrome, Edge, Firefox, Safari) that injects a
  `window.EIDChromeExt` JavaScript API into allow-listed pages.
* A **native application**, `beidconnect` (shared C++ source in
  [common](common)), installed separately on the user's machine, that
  does the actual smart card work (PC/SC) and talks to the browser
  extension over the
  [native messaging protocol](https://developer.chrome.com/docs/apps/nativeMessaging).

**Safari is the one exception**: there is no separate native application
on Safari — the same `common` C++ sources are linked directly into the
Safari App Extension itself, so the card-reading code runs in-process
inside the extension rather than as a spawned helper process. See
[SafariAppExtension/README.md](SafariAppExtension/README.md) for why and
how.

## Repository layout

| Path | What it is |
|---|---|
| [common](common) | Shared C++ source for the `beidconnect` native application — request handling, smart card access, native messaging protocol. See [common/README.md](common/README.md). |
| [ChromeExtension](ChromeExtension) | The Chrome/Edge/Firefox browser extension (content script, background service worker, build via gulp). See [ChromeExtension/README.md](ChromeExtension/README.md). |
| [SafariAppExtension](SafariAppExtension) | The Safari App Extension, which links `common` directly instead of spawning a native process. See [SafariAppExtension/README.md](SafariAppExtension/README.md). |
| [win32](win32) | Windows build of `beidconnect` (Visual Studio + WiX), producing user-mode and admin-mode MSI installers. See [win32/README.md](win32/README.md). |
| [macos](macos) | macOS build of `beidconnect` (Xcode + Apple packaging tools), producing a signed, notarized `.pkg`/`.dmg`. See [macos/README.md](macos/README.md). |
| [linux](linux) / [debian](debian) | RPM/`.deb` packaging metadata for the various Linux distributions `beidconnect` is built for. See [linux/README.repositories.md](linux/README.repositories.md) for publishing built packages into repositories. |
| [CI.md](CI.md) | What the GitLab CI pipeline ([.gitlab-ci.yml](.gitlab-ci.yml)) builds, by Linux distro family, on every commit. |
| [Versioning_update.md](Versioning_update.md) | Every file that carries a copy of the `beidconnect` version number, and which need updating together for a release. |

## Architecture

The diagrams below show the installation matrix for each OS — one
diagram per platform. These are deployment/packaging views, not
request-flow views — for how a single request actually travels from the
web page down to the smart card and back, see the sequence diagrams in
[ChromeExtension/README.md](ChromeExtension/README.md#source-code-structure-and-message-flow)
(Chrome/Edge/Firefox, native messaging),
[common/README.md](common/README.md#general-architecture) (inside
`beidconnect` itself) and
[SafariAppExtension/README.md](SafariAppExtension/README.md#message-flow)
(Safari's in-process variant).

### macOS

Safari, unlike the other browsers, never talks to a separate native
process — its App Extension links `common` directly and runs it
in-process, which is why its chain ends in an installed `.app` rather
than a `beidconnect` binary:

```mermaid
flowchart TD
    macSafari[Safari]
    macSafariExt["Safari App Extension<br/>(common/ linked in-process)"]
    macSafariPkg["BeIDConnect Extension.dmg<br/>installs to ~/Apps/BeIDConnect Extension.app<br/>(no separate native app)"]
    macBrowsers["Chrome / Edge / Opera"]
    macChromeExt["Chrome extension<br/>(Chrome Store/Edge Store)"]
    macFirefox[Firefox]
    macFirefoxExt["Firefox extension<br/>(FireFox Store)"]
    macNative["beidconnect.dmg<br/>(beidconnect native app)"]

    macSafari --> macSafariExt --> macSafariPkg
    macBrowsers --> macChromeExt --> macNative
    macFirefox --> macFirefoxExt --> macNative
```

### Windows 10 / 11

Chrome/Edge/Opera and Firefox both drive the same `beidconnect` native
messaging host underneath; the only choice is which installer registers
it — user-mode or admin-mode (see
[Per-user vs. per-machine installation](#per-user-vs-per-machine-installation)
below):

```mermaid
flowchart TD
    winBrowsers["Chrome / Edge / Opera"]
    winChromeExt["Chrome extension<br/>(Chrome Store/Edge Store)"]
    winFirefox[Firefox]
    winFirefoxExt["Firefox extension<br/>(FireFox Store)"]
    winMsi["beidconnect.msi — user install<br/>%LOCALAPPDATA%\BOSA\BeIDConnect\beidconnect.exe"]
    winAdminMsi["beidconnect_admin.msi — admin install<br/>Program Files (x86)\BOSA\beidconnect.exe"]

    winBrowsers --> winChromeExt --> winMsi
    winChromeExt --> winAdminMsi
    winFirefox --> winFirefoxExt --> winMsi
    winFirefoxExt --> winAdminMsi
```

### Linux

The Chrome/Edge and Firefox extensions are the exact same packages used
on macOS/Windows (marked `*` below) — only the native `beidconnect`
package differs, and it differs per distro family rather than per
browser, so each extension fans out to every distro family's own
package:

```mermaid
flowchart TD
    linChrome["Chrome / Edge"]
    linChromeExt["Chrome extension<br/>(Chrome Store/Edge Store)"]
    linFirefox[Firefox]
    linFirefoxExt["Firefox extension<br/>(FireFox Store)"]
    linEL["Enterprise Linux"]
    linFedora[Fedora]
    linSuse["openSUSE / Suse"]
    linDebian["Debian / Ubuntu"]
    linELPkg["Archive-el.rpm"]
    linFedoraPkg["Archive-fedora.rpm"]
    linSusePkg["Archive-Suse.rpm"]
    linDebianPkg["Archive-deb.deb"]

    linChrome --> linChromeExt
    linFirefox --> linFirefoxExt
    linChromeExt --> linEL & linFedora & linSuse & linDebian
    linFirefoxExt --> linEL & linFedora & linSuse & linDebian
    linEL --> linELPkg
    linFedora --> linFedoraPkg
    linSuse --> linSusePkg
    linDebian --> linDebianPkg
```

The distro coverage shown here is kept up to date in [CI.md](CI.md)
rather than in this diagram — "Enterprise Linux"/Fedora/Suse/Debian above
are package *families*, matching in spirit the Fedora / CentOS Stream /
openSUSE / Debian / Ubuntu families [CI.md](CI.md) documents building
today.

A couple of other things worth calling out that aren't obvious from the
diagrams alone:

* The Chrome/Edge/Opera browser row and its Chrome Web Store extension
  are literally the same package on macOS, Windows *and* Linux — only
  the `beidconnect` native app underneath differs (`.dmg`, `.msi`, or a
  distro package). Same for Firefox and its extension.
* The Firefox extension's historical distribution channel shown in the
  diagrams is an FTP-hosted `.xpi` (`beidconnect-fx.xpi`), separate from
  addons.mozilla.org.

## Per-user vs. per-machine installation

There's no such thing as an OS-level "install privilege" flag — the real
reason a non-admin user can't run a conventional installer is just that
it wants to write into `Program Files` and `HKEY_LOCAL_MACHINE`, both of
which require admin rights. A **per-user** install instead puts files in
the user's own space (e.g. `%LOCALAPPDATA%`) and writes to
`HKEY_CURRENT_USER`, so it needs no admin/IT involvement — but then *only*
that one user account can use it, and there's no way for an admin to
install it on a user's behalf; each user has to run it themselves (unless
something else, like a login script, automates that). A **per-machine**
install needs elevation once, but then works for every user of that
machine.

BeIDConnect supports both, as separate installers, for exactly this
reason — see
[win32/README.md](win32/README.md#admin-installation-vs-user-mode-installation)
for the full comparison (install paths, registry hives, and when to use
which). The same distinction shows up in the diagram above as
`beidconnect.msi` (per-user) vs. `beidconnect_admin.msi` (per-machine).
On macOS there is only a per-user install (see
[macos/README.md](macos/README.md#per-user-install-only--no-adminmachine-wide-package));
on Safari there's no separate native app to install at all, per-user or
otherwise, since it's linked into the extension itself.

## Further notes

A few other operational points that don't have a natural home in the
per-platform docs above:

* **Windows SmartScreen** can flag a newly built or freshly (re-)signed
  `beidconnect.exe`/installer as an unrecognized publisher until it's
  built up enough reputation — see
  [win32/README.md](win32/README.md#signing) for how signing is set up,
  and Microsoft's
  [SmartScreen overview](https://support.microsoft.com/en-us/topic/what-is-smartscreen-and-how-can-it-help-protect-me-1c9a874a-6826-be5e-45b1-67fa445a74c8)
  for background.
* **Linux smart card access is gated by `pcsc-lite`'s polkit policy** —
  a user may need to be granted access to the reader via polkit rules
  before `beidconnect` can talk to it. See the
  [PCSC project's own polkit documentation](https://github.com/LudovicRousseau/PCSC/blob/master/doc/README.polkit)
  and [Red Hat's guide to controlling smart card access via polkit](https://docs.redhat.com/en/documentation/red_hat_enterprise_linux/8/html/security_hardening/assembly_controlling-access-to-smart-cards-using-polkit_security-hardening#con_smart-card-access-control-through-polkit_assembly_controlling-access-to-smart-cards-using-polkit).
