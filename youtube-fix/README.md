# YouTube Fix 0.2.1 (beta)

Makes the preinstalled YouTube app work again on iPhone OS 3 (armv6): Featured, Most Viewed, Search, Favorites, History and playback.
No settings, no computer. Tested on an iPhone 2G with 3.1.3.

## How it works

The app's requests go to a small server inside the app itself (`127.0.0.1`, this phone only). It rebuilds the lists the old app expects,
downloads the video over TLS 1.2 (BearSSL) and changes its compression from Main profile CABAC to Baseline CAVLC while it plays,
because these phones cannot decode today's files. The last lists are kept on the phone.

## Limits

- Lists and video links come from the public TubeRepair server `tuberepair.uptimetrackers.com`, which is not ours. It sees your searches and
  the videos you open, over an unencrypted connection. If it stops, this tweak stops too.
- YouTube no longer has the old Featured and Most Viewed lists; they are made from new and popular videos.
- Heavy videos start after 12-16 seconds and need a steady Wi-Fi connection.
- Videos with B pictures look less smooth, and fades can be slightly off in brightness.
- Many official music videos do not open. Signing in, subscriptions and playlists do not work.

## Tests

`tests/t_server.c` runs the server on a computer, `tests/t_recode.c` recodes a raw H.264 file; compare the result with ffmpeg.

**Author:** iPhone4S67. Made with the help of Claude. Thanks to TubeRepair.
H.264 tables come from Cisco OpenH264 (BSD 2-clause, see `LICENSE.openh264`); TLS is BearSSL (MIT).
