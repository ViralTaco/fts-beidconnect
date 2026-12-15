# BeIDConnect Browser Extension

Browser extension (Chrome, Edge, Firefox) that lets a web page talk to the
BeIDConnect native application, which in turn talks to the eID smart card
reader. This extension does not contain any cryptographic or smart card
logic itself — it is only a message relay between the web page and the
locally installed native application.

## Building

Install the build tools once:

```
npm install
```

Build everything:

```
gulp
```

(see [gulpfile.js](gulpfile.js))

`gulp` runs the `default` task, which builds **three separate output
folders**, one per "flavour" of the extension. Each folder contains a
`chrome_v3`, `edge_v3` and `firefox_v3` sub-folder plus a matching `.zip` of
each, ready to be side-loaded or uploaded to a web store.

### targetDebug

Unpacked, unminified sources, straight copies of [src_v3/main](src_v3/main).
The manifest keeps the wildcard `content_scripts`/`web_accessible_resources`
matches (`*://*/*`, `file:///*`) from `src_v3/manifest`, i.e. **no domain
white list is applied**. This is what you load while developing: it lets
`page.js` be injected into any site, including `localhost`, a local
`file://` HTML page, or whatever web application you are debugging, without
having to add it to a white list first.

### targetRelease

Minified (Chrome/Edge) sources. Before writing the manifest, the
`content_scripts[0].matches` and `web_accessible_resources[0].matches`
arrays are rewritten to the `AllowedDomains` list declared at the top of
[gulpfile.js](gulpfile.js).
Outside of those domains the extension will not inject `page.js` at all, so
`window.EIDChromeExt` never becomes available and the page cannot reach the
native application. This is the flavour published to the browser stores.

### targetReleaseWithMinFin

Identical to `targetRelease`, but built against `AllowedDomainsWithMinFin`,
which adds `*.finbel.intra` to the white list for the FOD Financiën / SPF
Finances (MinFin) environment. Used for a separate store listing/deployment
that also needs to work on that intranet domain.

> Adding a new allowed site means editing `AllowedDomains` (or
> `AllowedDomainsWithMinFin`) in [gulpfile.js](gulpfile.js) and rebuilding —
> the debug build is unaffected since it never applies a white list.

## Loading the extension in a browser

### Chrome / Edge

Both are Chromium-based and can be side-loaded the same way:

1. Build with `gulp` (or use an already-built `targetDebug`/`targetRelease`
   folder).
2. Open `chrome://extensions` (or `edge://extensions`).
3. Enable **Developer mode**.
4. Click **Load unpacked** and select `targetDebug/chrome_v3` (or
   `targetDebug/edge_v3`, or the release equivalents).

Reloading after a rebuild is done from the same `chrome://extensions` page
(the refresh icon on the extension's card).

### Firefox

Firefox will only run one instance of a native-messaging-capable extension
with a given native manifest at a time in a really usable way, and more
importantly, `about:debugging` "Load Temporary Add-on" installs do **not**
persist across a browser restart. Because of that, the recommended flow to
debug the Firefox build is:

1. First install the **official/signed** BeIDConnect extension from
   addons.mozilla.org (or whatever distribution channel is currently used),
   so Firefox has a normal, permanent installation of the extension and its
   native messaging registration is confirmed to work.
2. Then, to test local changes, go to `about:debugging#/runtime/this-firefox`
   and use **Load Temporary Add-on...**, pointing it at the
   `manifest.json` inside `targetDebug/firefox_v3`.
3. The temporarily loaded build takes over for the current browser session;
   when Firefox restarts, the temporary add-on is gone and the official one
   (installed in step 1) is used again.

Loading only the temporary/debug build without the official one first can
leave Firefox in a state where native messaging permissions/registration
for `be.bosa.beidconnect` aren't set up the way a normal install would set
them up, which is why the official extension should be installed first.

## Native messaging host

The extension talks to the native application over Chrome/Firefox's
[Native Messaging](https://developer.chrome.com/docs/apps/nativeMessaging)
API, under the host name `be.bosa.beidconnect` (see `NATIVE_HOST` in
[background.js](src_v3/main/background.js)). The native host manifest
(installed by the BeIDConnect native application, see the platform install
folders such as [win32/install](../win32/install) or
[macos/install](../macos/install)) tells the browser the executable path
of the native application and which extension IDs are allowed to launch
it.

For users of DSS and IDP services using this extension:

1. Install the browser extension from the applicable web store.
2. Install the BeIDConnect native application, which registers the native
   messaging host manifest used by the extension to talk to the reader and
   smart card.
   * See the platform-specific installer/setup for the location of the
     native messaging host manifest and the binary location of
     `beidconnect`.
   * On Chrome, the default installation assumes the release channel of
     Chrome; for testing with a beta/dev channel of Chrome, copy the native
     messaging host files to that channel's equivalent native messaging
     location.

## Source code structure and message flow

The extension is split into three scripts under [src_v3/main](src_v3/main),
each running in a different privilege/isolation context, plus the native
application running outside the browser entirely:

```mermaid
sequenceDiagram
    participant Page as Web page JS<br/>(page.js, window.EIDChromeExt)
    participant Content as Content script<br/>(content.js, isolated world)
    participant Background as Background<br/>(background.js, service worker)
    participant Native as Native app<br/>(be.bosa.beidconnect)

    Page->>Content: window.postMessage<br/>(src: beidconnect.page)
    Content->>Background: chrome.runtime.sendMessage
    Background->>Native: chrome.runtime.sendNativeMessage
    Native-->>Background: native messaging response
    Background-->>Content: chrome.tabs.sendMessage<br/>(src: beidconnect.background)
    Content-->>Page: window.postMessage
```

* **[page.js](src_v3/main/page.js)** — runs in the **page's own JavaScript
  context** (the "main world"), not the extension's isolated content-script
  world. It is injected by `content.js` as a `<script>` tag rather than
  declared as a content script, precisely so that it runs with the page's
  own privileges and is visible to the page as a normal global
  (`window.EIDChromeExt`). It exposes the public API a web application
  calls (`getVersion`, `sign`, `auth`, `getUserCertificates`,
  `getUserCertificateChain`, `getId`, ...). Since it has no access to
  `chrome.runtime`, every call is turned into a `window.postMessage` with a
  generated `correlationId`, and a `Promise` is parked in
  `pendingPromises` until a reply carrying the same `correlationId` comes
  back. It has no direct access to the extension APIs — it is a plain,
  sandboxed page script.

* **[content.js](src_v3/main/content.js)** — the actual browser-extension
  **content script**, declared in the manifest with `run_at:
  document_start` and `all_frames: true`, so it runs early in the isolated
  world of every frame of every matched page. It has access to
  `chrome.runtime` (but not to the page's globals) and does two things: it
  injects `page.js` into the page as a `<script>` tag so the page gets its
  `EIDChromeExt` API, and it acts as the bridge between that page context
  and the background script — `window.postMessage` events tagged
  `src: "beidconnect.page"` are relayed to the background with
  `chrome.runtime.sendMessage`, and messages coming back from the
  background are relayed to the page with `window.postMessage`.

* **[background.js](src_v3/main/background.js)** — the extension's
  background service worker (Manifest V3 on Chrome/Edge; background page on
  Firefox). It is the only piece that talks to the outside world: it
  receives the forwarded request from the content script, strips/masks
  sensitive fields (e.g. the PIN is replaced with `********` before
  logging), and forwards the request to the native application via
  `chrome.runtime.sendNativeMessage(NATIVE_HOST, ...)`. The native
  application's response is sent back to the originating tab with
  `chrome.tabs.sendMessage`, tagged `src: "beidconnect.background"` so
  `content.js` (and, following it, `page.js`) knows how to route it. It
  also turns native-messaging-level failures (e.g. the native host not
  being installed, or being disabled by system policy) into a
  `technical_error`/`timeout` response so the web page's promise rejects
  instead of hanging.

Because `page.js` never talks to the browser extension APIs directly, the
white list enforced in the release manifests (see above) is really enforced
at the point `content.js`/`page.js` get injected at all: on a domain that
isn't in the `content_scripts`/`web_accessible_resources` match list,
`page.js` is never injected, `window.EIDChromeExt` never exists, and the
rest of the flow above never gets a chance to run.

`EXTENSIONPLATFORM` and the `beidconnect.page`/`beidconnect.background`
message `src` values are rewritten per browser by the gulp build (see
`taskMinifyjsV3Chrome`/`taskMinifyjsV3Edge`/`taskjsV3Firefox` in
[gulpfile.js](gulpfile.js)) so that Chrome, Edge and Firefox builds of the
extension use distinct message tags and don't cross-talk if a user happens
to have more than one of them installed at once.

This matters in particular for Edge: since Edge can install extensions
straight from the Chrome Web Store in addition to its own Add-ons store, a
user can easily end up with both the Chrome build and the Edge build of
BeIDConnect active in the same Edge browser at the same time. Both would
inject their own `page.js`/`content.js` into the same page and both listen
on `window.postMessage` for events tagged `beidconnect.page`/
`beidconnect.background` — without per-build renaming (`beidconnectchrome.*`
vs `beidconnectedge.*`), each extension's content script would also pick up
and try to answer the other extension's messages, since `postMessage` has
no notion of "this message is for extension X only". Renaming the tags per
platform scopes each build to its own message channel so the two
installations don't observe or respond to each other's traffic.
