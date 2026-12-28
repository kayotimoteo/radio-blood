# Radio Blood

A native Windows player for the São Paulo rock station [KISS FM 92.5](https://kissfm.com.br/),
written in [Blood](https://blood-lang.org/).

It plays the live stream, shows the song on air, and lists the songs before it. Album covers are
reprinted in red halftone, with a dripping record behind the sleeve.

![The Now Playing tab: a large song title beside a halftone album sleeve](docs/now-playing.png)

![The History tab: recent songs with times, covers and artists](docs/history.png)

These screenshots use `--demo`, which shows sample songs and a generated cover. With live data you
see the real album art.

## Build

You need Windows 10 or 11 (x86-64) and:

- [Blood](https://github.com/anomalyco/blood) 0.0.23. Its Windows support is experimental.
- LLVM with Clang 16 or newer and `lld-link`
- Visual Studio Build Tools with the C++ desktop workload and a Windows SDK

Then, in the project folder:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
.\dist\radio-blood.exe
```

The portable build loads its fonts from `dist/assets`.

### Windows installer

Install [NSIS](https://nsis.sourceforge.io/Download), then build the app and its installer in one step:

```powershell
winget install NSIS.NSIS
powershell -ExecutionPolicy Bypass -File build.ps1 -Installer
```

Share `dist/Radio-Blood-Setup.exe` to distribute the app as a single file.
Setup installs for the current Windows user and adds a Start menu shortcut. Remove it from
**Settings → Apps**.

## Use

Radio Blood starts the live stream when it opens. Pausing closes the stream, so Play
always takes you back to what is on air now.

| Key | Action |
| --- | --- |
| `Space` | Play or pause |
| `M` | Mute |
| `Up` / `Down` | Volume |
| `1` / `2` | Now Playing / History |

| Option | Effect |
| --- | --- |
| `--play` | Start the stream even with `--demo` or `--screenshot` |
| `--volume N` | Start at volume `N`, from 0 to 100 (default 30) |
| `--history` | Open on the History tab |
| `--demo` | Show sample songs instead of loading the playlist |
| `--screenshot FILE` | Save one frame as a PNG and quit, without opening a window |

## How it works

| File | Role |
| --- | --- |
| `src/main.blood` | Command line, window and main loop |
| `src/model.blood` | App state and a pure `update` function |
| `src/view.blood` | Everything on screen |
| `src/sync.blood` | Keeps audio, playlist and covers in step with the state |
| `src/playlist.blood` | Parses the playlist and formats times |
| `src/art.blood` | Draws the halftone sleeve, the record, stamps and icons |
| `src/host.blood` | Blood's side of the native bridge, and the station URLs |
| `native/host_win.c` | Media Foundation for audio, WinHTTP for downloads |

The playlist refreshes every 60 seconds. If the sound stops, the app shows
"Buffering…", and after 6 seconds of silence it reconnects. If
the playlist can't be reached, the app reads the station's public page, and if that fails too, the last
playlist stays on screen.

The playlist gives the time each song started but not its length, so the app shows how long the song
has been playing and has no progress bar.

### Use another station

Change `STREAM_URL`, `PLAYLIST_URL` and `STATION_PAGE` in `src/host.blood`, and the station name in `src/view.blood`. Playlist and
cover URLs must use HTTPS. The playlist must be JSON in this shape:

```json
{
  "success": true,
  "result": [
    {
      "track_artist": "U2",
      "track_title": "Sunday Bloody Sunday",
      "track_image": "https://example.com/cover.jpg",
      "track_played": 1798407547
    }
  ]
}
```

`track_played` is in Unix seconds. `track_image` may be empty.

## Develop

```powershell
blood check
blood lint
blood test
```

Blood is pre-alpha and changes between releases, so a newer compiler may need small fixes here.
Only Windows is supported. A port needs its own version of `native/host_win.c`.

## License and credits

The code is under the [MIT License](LICENSE). The bundled fonts,
[Anton](assets/fonts/Anton-OFL.txt) and [IBM Plex Mono](assets/fonts/IBMPlexMono-OFL.txt), are under
the SIL Open Font License.

This is an unofficial fan project, not affiliated with or endorsed by KISS FM or instant.audio, which
provides the playlist. The station's name, the broadcast and the album covers belong to their
owners. This repository contains no covers, logos or audio.
