# App Store Fix 0.6.0

Makes the original App Store open again on iOS 2 - 4.2.1 (armv6). Tested on an iPhone 2G with 3.1.3. Also made for iPhone 3G and iPod touch 1 and 2, which have the same type of processor; reports from them are welcome. iOS 1 has no App Store.

- Featured, Categories, Top 25, Search and app pages load again; pages and icons are kept on the phone.
- The store and language follow Settings > General > International > Region Format.
- Featured shows apps that are still in the store and run on iOS 4.2.1 or older. There are few: about 60 among 39,000 search results.
- Free apps are shown first in the other lists.

Browsing and search only: **signing in and downloading are not repaired**. The tweak never sees or stores an Apple ID. The tweak brings its own TLS 1.2, so TLSFix is not needed.

It turns on Apple's own `UnsignedBags` option for the store, because the signature of the store settings Apple sends today is damaged.
That means the phone no longer checks this signature.

**Author:** iPhone4S67. Made with the help of Claude.
