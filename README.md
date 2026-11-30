# asteroid-files

A file browser for [AsteroidOS](https://asteroidos.org), made for a round screen and a bezel.

| Folder | Text | Picture | Package |
|---|---|---|---|
| ![Folder](docs/folder.png) | ![Text](docs/text.png) | ![Picture](docs/picture.png) | ![Package](docs/package.png) |

- folders with sizes and dates, by name, date or size, with or without hidden files
- text of any length; pictures (PNG, JPEG, WebP, GIF, SVG, BMP), also those that move; what the control file of a package says
- of anything else: size, owner, rights and the first bytes
- English and Polish

## Use

The bezel goes through a folder row by row, faster when it is turned quickly. In a text and a picture it zooms; two fingers do, too. A double tap shows all of a picture. A swipe from the left edge goes back. Hold a file for its details, tap the title of a folder to sort it.

## Install

Build the package as described below and install it on the watch:

```sh
opkg install asteroid-files_*.ipk
```

## How it works

The app runs as the user and sees what the user may read. Names are bytes: control and direction characters in them are shown, not obeyed. Only regular files are opened. Pipes, sockets and devices are not, nor is anything in `/proc` or `/sys`, where reading may do something.

Folders and files are read in threads, a text in pieces of 64 KiB of which four are kept. Pictures are decoded by `files-decode`, a process of its own with limits on memory and time, so that a broken one cannot take down the app. Its size is checked before it is decoded.

Nothing leaves the watch.

## Build

Add `layer/` to `bblayers.conf` of an AsteroidOS build and run:

```sh
bitbake asteroid-files
```

The recipe builds the last commit on `main`. The package is in `tmp/deploy/ipk/`.

`tests/test-files.cpp` are the tests. `tests/render` draws the pages on a PC that has [qml-asteroid](https://github.com/AsteroidOS/qml-asteroid).

## License

GPL-3.0-or-later, see [`LICENSE.md`](LICENSE.md).
