# EasyRPG Player for Starkade

The source code of EasyRPG Player as used in [Starkade](https://starkade.app), an app for iPhone, iPad and Apple TV. It is
published here to meet the project's license. For EasyRPG Player itself, go to the upstream project.

## Upstream

- easyrpg-player: https://github.com/EasyRPG/Player.git at a99ca834b8560f6a39a4df5de2d3972523ba2f30
- liblcf: https://github.com/EasyRPG/liblcf.git at 6854310c3432e553fd4ae672ce861899c80c3bd0
- libpng: https://github.com/pnggroup/libpng.git at 3061454d980de7d53608f594194cfac722721d2a
- pixman: https://gitlab.freedesktop.org/pixman/pixman.git at 9cc163c9da0fb4da430641715313d95a6ec466d9
- libexpat: https://github.com/libexpat/libexpat.git at f31adfd584b7f6c50bbf4d22eb928538ffc9145a
- fmt: https://github.com/fmtlib/fmt.git at 407c905e45ad75fc29bf0f9bb7c5c2fd3475976f
- inih: https://github.com/benhoyt/inih.git at 26254ee9de7681f8825433415443e7116ff24b98
- ogg: https://github.com/xiph/ogg.git at be05b13e98b048f0b5a0f5fa8ce514d56db5f822
- vorbis: https://github.com/xiph/vorbis.git at 0657aee69dec8508a0011f47f3b69d7538e9d262
- speexdsp: https://github.com/xiph/speexdsp.git at 1b28a0f61bc31162979e1f26f3981fc3637095c8
- mpg123-1.33.4: its release tarball

## Changes

The first commit is the upstream source, unmodified. Later commits contain Starkade's changes, made in 2026, along with
the scripts that build it. System ROM files that upstream includes but the build does not use are left out.

## Building

On a Mac with Xcode, CMake and Ninja:

    SKIP_FETCH=1 Cores/build-cores.sh easyrpg

The result is in `Cores/out` (iPhone and iPad) and `Cores/out-tv` (Apple TV).

## License

See `LICENSE.txt`. Starkade's changes are released under the same license as the code they modify. The software comes
without warranty. Starkade is not affiliated with the upstream project or with any console maker.

Questions about this copy: support@starkade.app
