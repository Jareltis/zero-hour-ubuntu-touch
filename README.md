# Zero Hour on Ubuntu Touch (unofficial port)

A personal project: *Zero Hour*, the 2003 expansion of the real-time strategy game *Generals*, on
phones running Ubuntu Touch, with touch controls, the phone's on-screen keyboard and LAN play. It is
built on the port of the base game ([generals-ubuntu-touch](https://github.com/Jareltis/generals-ubuntu-touch));
the same source tree builds both games, as two separate apps.

- **Installing, playing, building:** [ubuntu-touch/README.md](ubuntu-touch/README.md), section
  "Zero Hour" (на русском: [ubuntu-touch/README.ru.md](ubuntu-touch/README.ru.md)).
- **The package for the phone** is on the Releases page of this repository.
- **No game data is included.** You need your own copy of the game, for example the Steam version
  of Zero Hour (it contains the base game's archives in its `ZH_Generals` folder).
- **Generals**, the base game, is ported in its own repository,
  [generals-ubuntu-touch](https://github.com/Jareltis/generals-ubuntu-touch); its package for the phone
  is released there.

> Not affiliated with or endorsed by Electronic Arts. "Command & Conquer" is a trademark of
> Electronic Arts Inc. This is a modified version of the program released by EA.

## Where it comes from

The port is built from the source code that Electronic Arts released under the GPL in 2025, through
the community projects [TheSuperHackers/GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode)
and [bobtista/GeneralsGameCode](https://github.com/bobtista/GeneralsGameCode) (Linux support with the
bgfx renderer, SDL3, OpenAL and FFmpeg). It starts from commit `36bcb4a` of the latter; this
repository keeps the Git history of those projects.

Documents that come from the upstream project and describe it, not this port:
[its README](docs/upstream/README.md), [INSTALLING.md](INSTALLING.md) and
[docs/BUILD](docs/BUILD/GETTING_THE_GAME_FILES.md) (its builds for PCs), [TESTING.md](TESTING.md).

## Contributing

Pull requests and issues are switched off: the port is developed by one person. If you want to take
it somewhere else, fork it, as the license allows. See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

GNU General Public License v3 or later, with the additional terms of Electronic Arts: see
[LICENSE.md](LICENSE.md). The game's data files are not covered by this license and are not part of
this repository. Credits and third-party components: see [ubuntu-touch/README.md](ubuntu-touch/README.md).
