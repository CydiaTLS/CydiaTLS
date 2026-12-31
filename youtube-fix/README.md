# YouTube Fix 0.4.0 (beta)

Makes the preinstalled YouTube app work again on iOS 1.0.2 - 4.2.1 (armv6): Featured, Most Viewed, Search, Favorites, History and playback.
No settings, no computer. Tested on an iPhone 2G with 3.1.3; users report that it works on an iPod touch 2. iOS 1 and 2 are supported since 0.4.0, checked against the YouTube apps
of 1.0.2, 1.1.1, 1.1.4 and 2.2.1 but not yet on a real device; reports are welcome. iPad is not supported.

iOS 1 has no MobileSubstrate, so there the package adds one load command to the YouTube app itself. Removing the package takes it out again.

Everything follows Settings > General > International > Region Format:

- The lists show videos in the country's own language and leave the others out: Russian for Russia, Hindi for India, NFL and SNL for the US.
- A search also looks for channels translated into that language. "mr beast" finds the Russian, Hindi or Spanish MrBeast channel first.
- Live broadcasts, which these phones cannot play, are left out.

## How it works

The app's requests go to a small server inside the app itself (reachable only on this phone). It rebuilds the lists the old app expects,
downloads the video over TLS 1.2 (BearSSL) and changes its compression from Main profile CABAC to Baseline CAVLC while it plays,
because these phones cannot decode today's files. The last lists are kept on the phone.

## Limits

- Lists and video links come from the public TubeRepair server `tuberepair.uptimetrackers.com`, which is not ours. It sees your searches and
  the videos you open, over an unencrypted connection. If it stops, this tweak stops too.
- YouTube no longer has the old Featured and Most Viewed lists; they are made from searches with words of your country. The language is guessed from the title, so a foreign video can still slip in.
- A video with several sound tracks plays only its original one. Another language is heard only if it has its own video.
- Heavy videos start after 12-16 seconds and need a steady Wi-Fi connection.
- Videos with B pictures look less smooth, and fades can be slightly off in brightness.
- Many official music videos do not open. Signing in, subscriptions and playlists do not work.

## Tests

`tests/t_server.c` runs the server on a computer, `tests/t_recode.c` recodes a raw H.264 file; compare the result with ffmpeg.

**Author:** iPhone4S67. Made with the help of Claude. Thanks to TubeRepair.
H.264 tables come from Cisco OpenH264 (BSD 2-clause, see `LICENSE.openh264`); TLS is BearSSL (MIT).
