# BeIDConnect native application — shared source

This directory contains the cross-platform C++ source of the **BeIDConnect
native application**, the program that talks to the eID card reader and
smart card on behalf of the [browser extension](../ChromeExtension/README.md)
(Chrome, Edge, Firefox) and the Safari extension. The same source in this
folder is compiled for **Windows** ([win32](../win32)), **macOS**
([macos](../macos)), and **Linux** ([linux](../linux), [debian](../debian)) —
each platform folder only adds the platform-specific project/packaging files
and a thin OS-specific entry point; the request handling, smart card, and
protocol logic below is shared.

## How it is invoked

`beidconnect` is a small executable with no long-running UI. [main.cpp](main.cpp)
looks at the command-line arguments and dispatches to one of four modes:

| Argument     | Mode                                                                 |
|--------------|-----------------------------------------------------------------------|
| *(none)*     | **Native messaging host** ([native.cpp](native.cpp)) — the normal mode, launched by the browser with stdin/stdout connected to the extension. Reads one request, handles it, writes one response, exits. |
| `-version`   | Prints `BEIDCONNECT_VERSION` (see [general.h](general.h)) and exits. |
| `-setup`     | ([setup.cpp](setup.cpp)) Generates the native messaging host manifest (the JSON file that tells Chrome/Edge/Firefox the executable path and which extension IDs may launch it) and registers it with the OS/browser. |
| `-test`      | ([test.cpp](test.cpp)) Runs a self-test suite, see [Test mode](#test-mode) below. |

In normal (no-argument) operation the process is spawned by the browser for
each request/response round trip — it is not a persistent background
service.

## General architecture

* **[comm.cpp](comm.cpp)/[comm.hpp](comm.hpp)** implement the
  [Chrome/Firefox native messaging protocol](https://developer.chrome.com/docs/apps/nativeMessaging):
  each message on stdin/stdout is a 4-byte little-endian length prefix
  followed by that many bytes of UTF-8 JSON. `readMessage()` reads one
  request off stdin (masking the `pin` field before logging it) and
  `sendMessage()` writes the JSON response to stdout with its length
  prefix. `comm.hpp` also defines the JSON field names
  (`BeidConnect_JSON_field`), the accepted `operation` values
  (`BeidConnect_operation`) and the possible `result` values
  (`BeidConnect_Result`) exchanged with the extension.
* **[Request.cpp](Request.cpp)/[RequestHandler.cpp](RequestHandler.cpp)**
  parse the incoming JSON (via `boost::property_tree`) and use a small
  factory (`RequestHandler::createRequestHandler`) to instantiate the
  concrete handler for the request's `operation` field:
  [VersionRequestHandler](VersionRequestHandler.cpp),
  [IDRequestHandler](IDRequestHandler.cpp),
  [UserCertsRequestHandler](UserCertsRequestHandler.cpp),
  [CertChainRequestHandler](CertChainRequestHandler.cpp) and
  [SignRequestHandler](SignRequestHandler.cpp) (used for both `SIGN` and
  `AUTH`, which only differ in which key usage/certificate is used). Each
  handler's `process()` returns the JSON response string; `post_process()`
  copies the `correlationId`/`operation` from the request into the response
  so the extension/web page can match replies to pending calls.
* **Card access** is abstracted behind [Card.hpp](Card.hpp)/
  [CardReader.hpp](CardReader.hpp)/[CardFactory.cpp](CardFactory.cpp):
  `CardFactory` looks at the ATR (Answer To Reset) of whatever is in the
  reader, matches it against a known card-type table, and returns a
  [BEIDCard](BEIDCard.cpp) (real Belgian eID, talking PC/SC APDUs through
  [SCard.cpp](SCard.cpp)). `ReaderList.cpp` enumerates the physical PC/SC
  readers attached to the machine so a request can target a specific
  reader or "All" of them.
* **[crypto.cpp](crypto.cpp)/[hash.cpp](hash.cpp)/[asn1.cpp](asn1.cpp)/
  [x509Util.cpp](x509Util.cpp)** provide the supporting cryptographic and
  ASN.1/X.509 parsing helpers used when building certificate/certificate
  chain responses and when preparing a digest for the card to sign.
* **[util.cpp](util.cpp)/[debughelper.cpp](debughelper.cpp)** are small
  shared helpers (string/base64 conversions, debug dumping) used across the
  handlers above.

The full round trip, from the browser extension down to the card and back,
looks like this:

```mermaid
sequenceDiagram
    participant Ext as Browser extension<br/>(background.js)
    participant Main as main.cpp<br/>(process spawned per request)
    participant Comm as comm.cpp<br/>(native messaging framing)
    participant Handler as RequestHandler<br/>(Version/ID/UserCerts/CertChain/Sign)
    participant Factory as CardFactory
    participant Card as BEIDCard
    participant Reader as CardReader (PC/SC)

    Ext->>Main: spawn beidconnect (stdin/stdout pipes)
    Ext->>Comm: write length-prefixed JSON request (stdin)
    Main->>Comm: readMessage()
    Comm-->>Main: request JSON (pin masked before logging)
    Main->>Handler: RequestHandler::createRequestHandler(operation)
    Handler->>Factory: get card for reader
    Factory->>Reader: connect() / read ATR
    Reader-->>Factory: ATR
    Factory-->>Handler: BEIDCard instance
    Handler->>Card: read files / sign digest (APDUs)
    Card->>Reader: apdu() / verify_pinpad()
    Reader-->>Card: APDU response
    Card-->>Handler: file bytes / signature
    Handler-->>Main: JSON response (result, correlationId, ...)
    Main->>Comm: sendMessage(response)
    Comm-->>Ext: write length-prefixed JSON response (stdout)
    Main--)Main: process exits
```

## Main messages the native application handles

Every request/response is a flat JSON object; the `operation` field
selects the handler (see `BeidConnect_operation` in [comm.hpp](comm.hpp)):

* **`VERSION`** — returns the installed `beidconnect` version, used by the
  extension/page to check compatibility (`EIDChromeExt.checkVersion` /
  `getVersion` on the JS side).
* **`ID`** — reads the identity file (and, depending on `idflags`, the
  address file, photo, certificates, integrity/signature data) off the
  eID card without requiring the PIN.
* **`USERCERTS`** — lists the user's certificates on the card, optionally
  filtered by `keyusage` (`NONREPUDIATION` / `DIGITALSIGNATURE`).
* **`CERTCHAIN`** — returns the full certificate chain (card cert, CA,
  root) for a given certificate.
* **`SIGN`** / **`AUTH`** — both handled by `SignRequestHandler`: sign a
  given `digest` with the requested `cert`/`algo`, prompting for the PIN
  either through the request's `pin` field or through the reader's own
  PIN pad (`isPinPad()`); `AUTH` and `SIGN` differ only in intent (which
  certificate/key usage is expected), not in the underlying card
  operation.

Every response carries a `result` field (`OK`, or one of the error codes in
`BeidConnect_Result` such as `no_card`, `no_reader`, `pin_incorrect`,
`pin_3_attempts_left`, `card_blocked`, `pin_timeout`, `cancel`, …) plus the
`correlationId`/`operation` echoed back from the request so the browser
extension can resolve the right pending JS promise.

## Logging

Logging is implemented in [log.cpp](log.cpp)/[log.hpp](log.hpp):
`log_info()`/`log_error()` append plain-text lines to a single log file
whose path is fixed per OS in [general.h](general.h):

* Windows: `C:\tmp\beidconnect.log`
* macOS / Linux: `/tmp/beidconnect.log`

All official build configurations (Windows `Makefile`/`.vcxproj`, the macOS
Xcode project) compile with `LOG_INFO=1`, so `log_info()` calls are active
in normal builds — logging isn't something you need to recompile for.

**The log file is not created automatically.** `log_info()`/`log_error()`
open the log path with `fopen(path, "a")`, but in practice `beidconnect`
only ever *appends* to that file — it does not create it if missing. So to
enable logging you must create the empty log file yourself first:

* **Windows**: create an empty file at `C:\tmp\beidconnect.log` (the
  `C:\tmp` folder itself must exist too), e.g. from a command prompt:
  `mkdir C:\tmp` then `type nul > C:\tmp\beidconnect.log`.
* **macOS / Linux**: create an empty file at `/tmp/beidconnect.log`, e.g.
  `touch /tmp/beidconnect.log`.

Once that file exists, every subsequent run of `beidconnect` appends to it.
To disable logging again, delete the file — it will not be recreated on
its own.

The log records both directions of every native-messaging exchange
(`readMessage`/`sendMessage` in [comm.cpp](comm.cpp)) with the `pin` field
replaced by `*` characters before it is written, plus info/error traces
from the request handlers and card/reader layer. There is no log rotation,
so the file grows until it is deleted manually.

## Test mode

Running the executable with `-test` (see [test.cpp](test.cpp)) exercises
the same `RequestHandler`/`CardFactory` code paths as a real request
against **whatever real reader(s) and real eID card are physically
attached to the machine** (enumerated through `ReaderList`, see above) —
it is not a mock and not a simulation, a genuine card must be inserted.

For each detected card, `-test` first drives every operation that doesn't
require the PIN directly against that real card: the `VERSION` echo, and
`getFile`/`ID` reads of the sign/auth/CA/root/RRN certificates, the
identity file, address file, photo, and their signature files. If a test
database file (see below) has an entry whose `SignCert` matches the
certificate actually read from the card, each of these is also compared
byte-for-byte against that entry's expected value.

**PIN-protected operations (`SIGN`/`AUTH`) are not attempted by default.**
They are only run — in SHA-256/384/512, plus a battery of tests that
expect specific error results (`pin_incorrect`, `card_blocked`,
`pin_3_attempts_left`, `cancel`, `pin_timeout`, …) — when the matching
test database entry explicitly sets `"DoPINOps": true` and provides the
card's real `PIN`. With no test database file present, or none of its
entries matching the card's certificate, the lookup falls back to a
default, empty entry (`DoPINOps: false`), so signing/authentication (and
the real PIN attempt counter on the card) are left untouched. In other
words, testing PIN-protected commands against a real card is an explicit
opt-in: you must create the test database file with that card's
`SignCert` and PIN before `-test` will exercise them.

This default is a deliberate safety measure, not an oversight — [test.cpp](test.cpp)
even says so directly in a comment right before the check: *"Check signing
command only on the preconfigured (defined in the code) test smart card to
avoid locking a real card"*. A real eID card blocks itself after 3
consecutive wrong PIN entries, permanently disabling the
signing/authentication key until it is unblocked with a PUK code (or, in
some cases, not at all). The `signCert->getBase64() == tc.SignCert &&
tc.DoPINOps` check gates the entire `SIGN`/`AUTH` test block, so unless
the card actually inserted matches a `SignCert` you explicitly listed in
the test database with `DoPINOps: true`, no `SIGN`/`AUTH` request — and
therefore no PIN verification attempt at all — is ever sent to that card.
That is what lets you safely run `-test` against *any* real eID card to
check the non-PIN operations, without any risk of accidentally consuming
PIN attempts or blocking someone else's card; only a card you've
deliberately configured with its own PIN in the test database will ever
have its PIN checked.

The test database file's path is fixed per OS in [general.h](general.h):

* Windows: `C:\tmp\beidconnecttestdb.json`
* macOS / Linux: `/tmp/beidconnecttestdb.json`

The expected structure of that file (a `"cards"` array, each entry
providing `SignCert`/`AuthCert`/`CACert`/`ROOTCert`/`RRNCert`, `DoPINOps`,
the `PIN`, and the raw `IdFile`/`AddrFile`/`Photo`/`IdSigFile`/
`AddrSigFile` reference blobs) is documented in the large comment at the
top of [test.cpp](test.cpp), which also doubles as a ready-to-use sample
file. `-test` prints a pass/fail summary comparing each response against
the expected result and, where applicable, the expected file contents.
