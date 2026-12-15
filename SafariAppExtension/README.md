# BeIDConnect — Safari App Extension

This folder builds the Safari version of BeIDConnect. It talks to the
same [Belgian eID card/reader logic in ../common](../common/README.md)
as the [Chrome/Edge/Firefox extension](../ChromeExtension/README.md) and
the [standalone macOS native app](../macos/README.md), and exposes the
same `window.EIDChromeExt` JavaScript API to web pages — but it is built
and wired together completely differently under the hood, because Safari
App Extensions don't work like Chrome/Firefox native messaging hosts.
The signing/notarization caveats and the installation quirk described
below come straight from the developer's own notes in
[SafariAppExtension/README.TXT](SafariAppExtension/README.TXT), kept here
for reference alongside the rest of this document.

## Architecture: no separate native process

The Chrome/Edge/Firefox extension spawns a standalone `beidconnect`
process per request and talks to it over stdin/stdout (native messaging —
see [../ChromeExtension/README.md](../ChromeExtension/README.md) and
[../common/README.md](../common/README.md)). Safari App Extensions have
no equivalent facility, so this project takes a different approach:
**[SafariExtensionHandler.mm](SafariAppExtension%20Extension/SafariExtensionHandler.mm)
links the shared `common` C++ sources directly into the Safari extension
itself** and calls `RequestHandler::createRequestHandler(...)->process()`
**in-process** — there is no separate `beidconnect` binary and no native
messaging protocol involved on macOS/Safari at all.

Two bundles make up the product (both built from the single
[BeIDConnect.xcodeproj](BeIDConnect.xcodeproj)):

* **`BeIDConnect Extension.app`** ([SafariAppExtension](SafariAppExtension)) —
  a minimal container app (`AppDelegate`/`ViewController`, no real UI of
  its own). Its only purpose is to exist and be installed/opened once, so
  macOS registers the App Extension it embeds and lets it show up under
  Safari's Extensions preferences.
* **`BeIDConnect Extension.appex`** ([SafariAppExtension Extension](SafariAppExtension%20Extension)) —
  the actual Safari App Extension, bundled inside
  `BeIDConnect Extension.app/Contents/PlugIns/`. This is where
  `SafariExtensionHandler.mm` and the linked-in `common` request-handling
  code live, alongside the extension's own `content.js`/`page.js`.

## Message flow

```mermaid
sequenceDiagram
    participant Page as Web page JS<br/>(page.js, window.EIDChromeExt)
    participant Content as content.js<br/>(Safari content script)
    participant Handler as SafariExtensionHandler.mm<br/>(in the .appex, linked common/RequestHandler)
    participant Card as CardFactory / BEIDCard<br/>(same common/ code)

    Page->>Content: window.postMessage<br/>(src: page.js)
    Content->>Handler: safari.extension.dispatchMessage("message_toapp", data)
    Handler->>Handler: RequestHandler::createRequestHandler(json)->process()
    Handler->>Card: read files / sign digest (in-process call)
    Card-->>Handler: result
    Handler-->>Content: page.dispatchMessageToScriptWithName("message_fromapp", ...)
    Content-->>Page: window.postMessage
```

* **[page.js](SafariAppExtension%20Extension/page.js)** is essentially the
  same `EIDChromeExt` implementation as the Chrome/Edge/Firefox one (same
  API: `getVersion`, `sign`, `auth`, `getUserCertificates`,
  `getUserCertificateChain`, `getId`) — it's injected into the page the
  same way, and talks to `content.js` with `window.postMessage`, tagging
  its own messages with `src: "page.js"` instead of `"beidconnect.page"`.
* **[content.js](SafariAppExtension%20Extension/content.js)** relays those
  messages to the extension handler with
  `safari.extension.dispatchMessage("message_toapp", event.data)` (instead
  of `chrome.runtime.sendMessage`), and relays the reply back to the page
  with `window.postMessage`, received via
  `safari.self.addEventListener("message", ...)`.
* **`content.js` also contains a debug-only keep-alive**:
  `setInterval(() => safari.extension.dispatchMessage("ping", {}), 3000)`,
  with a comment in the source itself noting it exists "to keep extension
  alive when debugging in safari, deactivate for production". It is
  currently always active — worth being aware of (and disabling) before
  treating a production build as final, since it's a live ping firing
  every 3 seconds on every page the content script runs on.
* **[SafariExtensionHandler.mm](SafariAppExtension%20Extension/SafariExtensionHandler.mm)**
  receives `message_toapp`, serializes the `userInfo` dictionary back to
  JSON, and passes it straight into `RequestHandler::createRequestHandler`
  — the exact same factory/handler classes documented in
  [../common/README.md](../common/README.md) (`VersionRequestHandler`,
  `IDRequestHandler`, `SignRequestHandler`, etc.), running inside the
  extension process itself rather than a spawned one.

## Domain restriction

Where the Chrome extension enforces its allowed-domains list at build
time by rewriting the manifest per gulp target (debug vs. release, see
[../ChromeExtension/README.md](../ChromeExtension/README.md)), the Safari
extension bakes its allow-list directly into
[SafariAppExtension Extension/Info.plist](SafariAppExtension%20Extension/Info.plist)
as `SFSafariWebsiteAccess` (`Level: Some`, with an `Allowed Domains` array
— `*.belgium.be`, `*.fgov.be`, `*.fed.be`, `*.yourict.be`,
`*.finbel.intra`, and the known SharePoint tenants). There is only one
Xcode configuration here, so — unlike the Chrome extension's separate
wide-open debug build — changing or widening the allowed domains means
editing this `Info.plist` and rebuilding.

## Entitlements

Both the container app
([SafariAppExtension.entitlements](SafariAppExtension/SafariAppExtension.entitlements))
and the extension
([SafariAppExtension_Extension.entitlements](SafariAppExtension%20Extension/SafariAppExtension_Extension.entitlements))
declare the same three entitlements:

* `com.apple.security.app-sandbox` — the extension runs sandboxed, as
  required for any Safari App Extension.
* `com.apple.security.smartcard` — punches through the sandbox
  specifically to allow PC/SC smart card reader access, which is what
  lets the linked-in `common` card-reading code talk to the eID reader
  despite the sandbox.
* `com.apple.security.automation.apple-events` — allows sending Apple
  events to other applications.

## Building: `makefile`

```
make            # build the app+extension, the install pkg, and the dmg
make notarise   # submit the built dmg to Apple for notarization
make staple     # staple the notarization ticket to the dmg
make clean
```

This follows the same Apple-packaging pattern as
[../macos/makefile](../macos/README.md#building-makefile):
`xcodebuild install` builds `BeIDConnect.xcodeproj`, `pkgbuild` wraps the
result plus [install/scripts](install/scripts) into a component package
described by [install/BeIDConnectComponent.plist](install/BeIDConnectComponent.plist),
`productbuild` wraps that into the user-facing
`BeIDConnect Extension-install.pkg` (license/readme from
[install/install_resources](install/install_resources), described by
[install/distribution.plist](install/distribution.plist)), and `hdiutil`
packages it into `BeIDConnect_Extension_<version>.dmg`, which is then
`codesign`ed. Unlike [../macos/makefile](../macos/README.md), there is no
separate uninstall package built here.

### Signing must happen in Xcode, not in the makefile

The two `codesign` lines for the app/extension binaries in the makefile
are **commented out** on purpose — signing is done through the Xcode
project's own signing settings when `xcodebuild install` runs, not
re-applied afterward by the makefile. This isn't an oversight: per
[SafariAppExtension/README.TXT](SafariAppExtension/README.TXT), trying to
overwrite the signature in the makefile after the Xcode build causes
"weird effects" at install time. Both the container `.app` **and** the
embedded `.appex` need to be correctly signed (with the Developer ID
Application certificate) for notarization/Gatekeeper to accept the
result — as with the [macOS build](../macos/README.md#signing), a
**Developer ID Installer** certificate is separately required to sign the
`.pkg` for distribution outside the Mac App Store.

### Known installation quirk

Also from [SafariAppExtension/README.TXT](SafariAppExtension/README.TXT):
after installing, the app is launched once so its extension (ID
`be.bosa.eidapp-extension`) can be enabled from Safari's Extensions
preferences — but especially when re-installing from a downloaded
package, the extension sometimes doesn't get registered with Safari on
the first try. Re-installing (or re-launching the app) resolves it. This
has not been observed when running from Xcode in debug.

## Notarization

Same process and caveats as the [standalone macOS app](../macos/README.md#notarization) —
the app must be notarized before distribution, `make notarise` submits
the built `.dmg`, and `make staple` attaches the resulting ticket to it
so Gatekeeper can verify it offline.

## Xcode project

Open [BeIDConnect.xcodeproj](BeIDConnect.xcodeproj) directly to edit,
build and debug both the container app and the extension without going
through the `makefile`. Debugging from Xcode is also the more reliable
way to test the extension's registration with Safari — see the
installation quirk above.
