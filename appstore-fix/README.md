# App Store Fix 0.5.1

Makes the original App Store open again on iPhone OS 3 (armv6). Tested on an iPhone 2G with 3.1.3.

- Featured, Categories, Top 25, Search and app pages load again; pages and icons are kept on the phone.
- The store and language follow Settings > General > International > Region Format.
- Free apps are shown first.

Browsing and search only: **downloading apps does not work yet**. A TLS fix such as TLSFix is required.

It turns on Apple's own `UnsignedBags` option for the store, because the signature of the store settings Apple sends today is damaged.
That means the phone no longer checks this signature.

**Author:** iPhone4S67. Made with the help of Claude.
