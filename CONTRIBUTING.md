# Contributing to daw4all

Thank you for wanting to help! Bug reports, ideas, fixes and ports to new
devices are all welcome.

## Reporting a bug
Open an [issue](https://github.com/kimschultzdev/daw4all/issues), or send a message on
Instagram to **@kimschultz.jpg** (Kim Schultz, [kimschultz.com.br](https://kimschultz.com.br)).
Please say:

- which device or computer you're on,
- what you were doing when it happened,
- and, if you can, the log or a short recording.

## Changing the code
1. Build and test: `make host && make test`. See [`docs/DEVELOPING.md`](docs/DEVELOPING.md).
2. Keep the code light: it has to run on a Cortex-A35 handheld (R36 Ultra).
3. Update `docs/CHANGELOG.md`, the README and `port/daw4all/CONTROLS.md`. The button map is fixed for 1.x (`make test` checks it). Change the engines in their own repos, not in `third_party/` when you change something people will notice.
4. Open a pull request that says what changed and how you tested it.

By contributing you agree that your work is published under the project's licence,
GPL-3.0-or-later.

Be kind to each other. This is a project made for the love of making music
on small devices.
