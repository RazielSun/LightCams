# Contributing

Open an issue with the engine version, the platform, the mode and rig settings that show the problem (a
`Tools/lib/lc_make_rig.py` JSON spec is the shortest way to share them) and what the camera did against what you
expected.

## Making a change

1. Read [AGENTS.md](AGENTS.md): the rules hold for people too, the clean-room rule above all. Do not copy or
   transcribe code from another camera system; write from [docs/contract.md](docs/contract.md) and tests.
2. Add a spec in `Source/LightCamsTests/Specs/`, and a row in [docs/provenance.md](docs/provenance.md) for every new
   file (`Tools/lc_provenance_check.sh` checks it).
3. Run `python3 Tools/check_plugin.py --engine <engine root>` on Unreal Engine 5.8 and 5.9, or say which one you have.
4. Describe a visible change in [CHANGELOG.md](CHANGELOG.md), and in [docs/contract.md](docs/contract.md) when it
   changes behaviour.
5. In the pull request, say what you ran and what you could not check.

**Where a pull request goes.** This repository is exported from a private one, where LightCams is developed. Pull requests
are welcome: a merged one is applied there and comes back with the next export, so its commit here may be replaced by
the export's.

Contributions are licensed under [MIT](LICENSE).
