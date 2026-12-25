# Radio metadata attribution
Numeric song identifiers in src/song_text.inc are derived from the radio_tracks.json data in [GTA-VI-Rich-Presence by michaelpopi1](https://github.com/michaelpopi1/GTA-VI-Rich-Presence), GPL-3.0 (see LICENSE). The VISE entity song text API usage was checked against scripts/discord_rpc.luau. This version groups numeric keys by track, keeps groups with two local identifiers whose titles agree with the source, then maps additional keys to the smaller local identifier. No third-party executable is included.
Source data SHA-256 f0e15d4b50a7756c25915839c068d82f50e8237f309cd6f6884e337688ea24be

R4 adds title/artist pairs for otherwise unmatched numeric identifiers from the same GPL-3.0 source. Only entries with both fields present are used. Identity pairs in src/song_text.inc are for metadata display only. The local music.vsmd takes precedence. No lyrics or audio are imported.
