# Teleport Logistics

![Teleport Logistics](docs/media/banner-blueprint-white.png)

[![Get it on ficsit.app](https://img.shields.io/badge/Get%20it%20on-ficsit.app-f28a1e?style=for-the-badge)](https://ficsit.app/mod/TeleportLogistics)

An unofficial [Satisfactory](https://www.satisfactorygame.com/) mod: long-distance transport for items, fluids and players. Send items and fluids between distant factories over named routes, and travel between powered Personnel Teleporters. Get it on [ficsit.app](https://ficsit.app/mod/TeleportLogistics) or from [GitHub releases](https://github.com/josh-tf/teleport-logistics/releases/latest).

Built for Satisfactory 1.2.6 (CL520140) with SML 3.12.1. Windows client, plus Windows and Linux dedicated servers. Compatible with [Hyperbelt](https://ficsit.app/mod/Hyperbelt). See also [Hyperpipes](https://ficsit.app/mod/Hyperpipes), six tiers of pipe up to 60,000 m³ a minute.

![Item and Fluid Teleporters, the Teleporter Hub and the Personnel Teleporter](docs/media/lineup-buildings.png)

## Get started

1. Unlock **Teleport Logistics** at Tier 5 in the HUB.
2. Build an **Item (In)** and an **Item (Out)** from the **Teleporter** category.
3. Press **E** on each, enter the same route name, and apply.
4. Belt into the In; belt out of the Out. Fluids work the same way with pipes.

A **Teleporter Hub** is optional: it adds a named channel and lets you rename, pause and delete routes. At Tier 9, **Personnel Teleporters** let your Pioneer travel between any two powered ones.

| Building | Power | Buffer |
| --- | --- | --- |
| Item (In) / (Out) | None | 256 items |
| Fluid (In) / (Out) | None | 50 m³ |
| Teleporter Hub | 5 MW | None |
| Personnel Teleporter | 50 MW each end | None |

Endpoints have no rate limit of their own; they move whatever the belt or pipe carries.

**[Full documentation on the wiki](https://github.com/josh-tf/teleport-logistics/wiki)** · [Changelog](CHANGELOG.md) · [Report a problem](https://github.com/josh-tf/teleport-logistics/issues)

Use the same mod version on host and clients, and keep a backup of saves you test with.

## Works with

None of these are needed, but they work well together:

- **[Hyperbelt](https://github.com/josh-tf/hyperbelt)**: one Item Teleporter takes a Hyperbelt Flux at its full 240,000 items a minute.
- **[Hyperpipes](https://github.com/josh-tf/hyperpipes)**: Fluid Teleporters have no limit of their own: they move what the pipe carries.
- **[Hypermonitors](https://github.com/josh-tf/hypermonitors)**: from Hypermonitors 0.5.2 and Teleport Logistics 0.7.0, a monitor on a teleporter shows its name, channel, route and network icon, with the rate through it. On a Personnel Teleporter or Hub it shows whether it is ready.

## Help translate

Versions after 0.5.20 follow your game's language. Teleport Logistics comes in English, German, French, Italian, Spanish, Brazilian Portuguese, Polish, Russian, Ukrainian, Japanese, Korean, and Simplified and Traditional Chinese.

The translations are AI-made, so some lines may sound wrong. Fixes and new languages are welcome:

- **On GitHub:** edit your language's file in [translations](https://github.com/josh-tf/teleport-logistics/tree/main/translations) and open a pull request. For a new language, copy `en.po` and fill in each `msgstr`.
- **By email:** send the English line and your better version to `satisfactory (at) josh.tf`.

## See also

Teleport Logistics is part of **[the Hyper series](https://github.com/josh-tf/hyper-series)**. That page shows all the mods and how they work together.

- **[Hyperbelt](https://ficsit.app/mod/Hyperbelt)** ([GitHub](https://github.com/josh-tf/hyperbelt)): six tiers of belt and lift plus the Flux, up to 240,000 items a minute. One Teleport Logistics input takes it at full speed: its 256-item buffer carries a full Flux even on a 30 Hz dedicated server.
- **[Hyperpipes](https://ficsit.app/mod/Hyperpipes)** ([GitHub](https://github.com/josh-tf/hyperpipes)): six tiers of pipe plus the Flux, up to 60,000 m³ of fluid a minute.
- **[Hypermachines](https://ficsit.app/mod/Hypermachines)** ([GitHub](https://github.com/josh-tf/hypermachines)): every production machine, extractor and generator in six tiers plus the Flux, up to 240,000 items a minute.
- **[Hyperdrones](https://github.com/josh-tf/hyperdrones)**: drone ports and drones in six tiers plus the Flux, with routes of many stops.
- **[Hypermonitors](https://github.com/josh-tf/hypermonitors)**: monitors for belts, pipes, machines, power and drone ports, and screens that list them all.
- **[Hypertweaks](https://ficsit.app/mod/Hypertweaks)** ([GitHub](https://github.com/josh-tf/hypertweaks)): 27 quality of life settings, all off until you change one.
- **[Hyperdepot](https://ficsit.app/mod/Hyperdepot)** ([GitHub](https://github.com/josh-tf/hyperdepot)): put items from the Dimensional Depot onto belts, and upload or restock with a key.
- **[Hyperspawner](https://ficsit.app/mod/Hyperspawner)** ([GitHub](https://github.com/josh-tf/hyperspawner)): item and fluid spawners and sinks, for testing.

## Development

```sh
bash scripts/test.sh
```

[Build instructions](docs/development.md) · [Architecture](docs/architecture.md) · [Model viewer](tools/model-viewer/README.md)

`translations/` holds the text of the mod, one `.po` file per language. English comes from the source, so change it there and run `python3 scripts/localize.py`. To add a language, copy `en.po` to its code (`de.po`, `pt-BR.po`) and translate each `msgstr`. The build compiles them into the mod.

## Credits

SFUIKIT artwork by Deantendo and Treelo, adapted under CC BY-SA 4.0. Satisfactory and FICSIT belong to Coffee Stain. See [third-party credits](THIRD-PARTY-NOTICES.md).
