<img src="assets/icon.png" width="128" alt="CydiaTLS icon">

# CydiaTLS

HTTPS repositories in Cydia on armv6 devices: iPhone 2G, iPhone 3G, iPod touch 1 and 2 (iOS 1 – 4.2.1).

**Status: 0.1.1.** Installed on a real device, where HTTPS repositories were added in Cydia successfully.
Not every supported model and iOS version has been tried; reports are welcome.

**Author:** iPhone 4S · TikTok: [@iphone4s.67](https://www.tiktok.com/@iphone4s.67)

## Why HTTPS fails

These iOS versions only speak TLS 1.0, and today's servers require TLS 1.2 or newer. The connection is refused
before certificates matter, so installing new root certificates does not help.

## How it works

A small daemon listens on `127.0.0.1:8124`, reachable only from the device itself. It fetches
`https://host/path` over TLS 1.2 (BearSSL), checks the certificate, and hands the result to Cydia as plain HTTP.

## Install

| iOS | File |
|---|---|
| 2.0 – 4.2.1 | `cydiatls_0.1.1_iphoneos-arm.deb` |
| 1.x | `cydiatls_0.1.1_darwin-arm.deb` |

Add this source in Cydia (plain HTTP, so it works before CydiaTLS is installed), then install **CydiaTLS**:

    http://cydiatls.surge.sh/

Or copy the file above to the device and run `dpkg -i <file>` as root. Restart the device afterwards.

## Use

- **iOS 2 – 4 with MobileSubstrate:** add the `https://` address in Cydia as usual; it is converted for you.
- **iOS 1, or if that does not work:** replace `https://` with `http://127.0.0.1:8124/`.
  For example `https://havoc.app/` becomes `http://127.0.0.1:8124/havoc.app/`.
  Opening `http://127.0.0.1:8124/` in Safari shows a converter and confirms the daemon is running.

## Limits

- The date on the device must be correct, or certificates are rejected.
- TLS 1.3-only servers are not supported.
- A repository that loads does not mean its packages support armv6 or your iOS version.
- HTTPS sources already in Cydia are not converted; remove them and add them again.

## Build

Linux or WSL with [Theos](https://theos.dev) and [BearSSL](https://bearssl.org):

    BEARSSL=/path/to/BearSSL CACERT=/path/to/cacert.pem ./build.sh
    BEARSSL=/path/to/BearSSL tests/test.sh
    python tests/emulate.py build/cydiatls /havoc.app/Release 200

Publish the Cydia repository:

    python make-repo.py
    npx surge build/http-repo cydiatls.surge.sh --force http
