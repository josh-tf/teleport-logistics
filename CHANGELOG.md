# Changelog

## 0.8.1

- The item and fluid teleporter windows now tell you when the route name is missing. Apply stays greyed out until you choose a route or enter a new name, but the window only said "Apply to save". ([#28](https://github.com/josh-tf/teleport-logistics/issues/28))
- The [wiki](https://github.com/josh-tf/teleport-logistics/wiki/Channels-and-Routes) explains routes and channels more clearly, with pictures of the current windows.

## 0.8.0

- Pausing a route from a hub now stops its inputs filling. Its outputs still empty onto their belts and pipes, and each teleporter keeps its own on or standby setting.
- A hub can clear every buffer on a paused route at once, after a confirmation. This destroys the items or fluid in them.
- A hub can move a route to another channel. Its teleporters move with it, and nothing has to be emptied.
- Choose what the map shows: item and fluid teleporters, hubs and Personnel Teleporters each have their own switch, and "Map markers" at the bottom of any teleporter window can show one hub's only. In multiplayer the host's settings count for everyone.
- The map shows at most 5,000 hubs and item and fluid teleporters, hubs first. You can set this up to 10,000. Tens of thousands of markers could crash the game when the map opened.
- Channels and routes are listed in natural order, so Mine 2 comes before Mine 10. Default stays first.
- A teleporter shows Idle when its route is moving nothing. Its window no longer repeats the route's name or the word Enabled.
- Teleporter Hubs and Personnel Teleporters work without a power line when the game's No Power setting is on.
- Thanks to JiXeR-Droid for the map marker and sorting changes, and to dodgeress84 for the hub suggestions.

## 0.7.0

- Personnel Teleporters can be assigned to a Teleporter Hub, like item and fluid teleporters. The destination list is grouped by hub, and you can narrow it to one. You can still travel to every teleporter, and you do not need a hub to travel.
- A Personnel Teleporter's name now shows on the beam above its arch, front and back, with its icon and its hub's name. It appears once you have named the teleporter. Turn "Show on arch" off to hide it, for example if you already put a sign there.
- New Personnel Teleporter window: hubs down the side, distance to each destination, and coloured ready, unpowered and cooldown states. The search also finds hubs.
- On the map, a Personnel Teleporter's hub shows before its name.
- The Teleporter Hub window is now one list: its routes, then the Personnel Teleporters assigned to it, with their icon, position and whether they are ready. Click a route to open its endpoints and controls under it. One search covers both.
- A Teleporter Hub can have an icon for its network. Its Personnel Teleporters show it on their arch, beside the hub's name.
- Hypermonitors can read a teleporter's name, route, network icon, flow and buffer. This needs a Hypermonitors version that supports it.
- Buildings no longer look bent or spiky from a distance (from about 20 m).
- Fixed a possible crash in the build menu with "Show in the Logistics build menu tab" turned on.
- Teleporters you have already built keep their names and icons, and start without a hub. Hubs start without an icon.

## 0.6.0

- All six buildings have new models and icons, in the style of the Hyper mods. Item and Fluid Teleporters now carry an aerial: a dish on the In, a mast on the Out.
- Inputs now glow blue and outputs amber, with arrows that point the way the cargo goes. They were mint and orange.
- Nothing else can be built inside a teleporter, hub or Personnel Teleporter any more.
- Routes, belts, pipes and power lines on what you have built are kept. A sign on a hub may no longer sit on its pad: remove it and place it again.

## 0.5.24

- Fixed teleporters losing their copied route when several are placed at once, for example with Smart!. Only the first one kept the route and the rest were Unassigned. ([#7](https://github.com/josh-tf/teleport-logistics/issues/7))
- Teleporters already placed without a route are not repaired. Set their route again, or copy and paste it from a working one.

## 0.5.23

- Fixed copies of a hub blueprint losing routes on large networks. The limit of 256 routes covered the whole network, so once it was reached a newly placed copy was missing some or all of its routes, and the endpoints on them moved nothing. Nothing in the game said so.
- The limit is now 256 routes per channel. Each placed copy has a channel of its own, so it always gets all its routes. Default and every hub channel can hold 256 each.
- Copies that already lost routes are not repaired. Set the route again on any endpoint that shows as Unassigned, or place the blueprint again.

## 0.5.22

- Fluid teleporters keep up with pipes up to 60,000 m³/min. On fast modded pipes they used to stop well short of their old 6,000 limit (about 1,500 m³/min on a Hyperpipe Mk.6). Tested at the full 60,000 on Hyperpipe Mk.6, and at 600 on the game's Mk.2 pipe as before.
- New setting, "Show in the Logistics build menu tab": moves the teleporters from their own Teleporter tab to the end of the Logistics tab. Off by default. (Mods > Teleport Logistics in the pause menu.)

## 0.5.21

- The mod now follows your game's language. Added German, French, Italian, Spanish, Brazilian Portuguese, Polish, Russian, Ukrainian, Japanese, Korean, and Simplified and Traditional Chinese.
- The translations are AI-made, so some lines may sound wrong. Fixes and new languages are welcome: see [Help translate](https://github.com/josh-tf/teleport-logistics#help-translate).
- The message in an empty Personnel Teleporter list wraps onto a second line instead of being cut off.

## 0.5.20

- New icons for every teleporter, at the same angle, size and lighting as the game's own building icons.
- Teleporters no longer look dark and blurry for a moment the first time you place one.
- Teleport Logistics' settings stay as you set them after you restart the game.

## 0.5.19

- Better frame rate in big bases: teleporter buildings stop drawing beyond 250 m, no longer cast distant shadows, and switch to their simpler models sooner. Up close they look the same.
- The map no longer retries a teleporter marker every frame when the map isn't ready for it; it retries once a second.

## 0.5.18

- Teleporter Hubs now work in blueprints. Name a hub and set up its routes in the Blueprint Designer, and every placed copy gets a channel of its own with the same name (numbered if the name is taken) and the same routes, with the endpoints from the blueprint already on them. Endpoints in a blueprint can still use Default or a hub that is already in the world. Personnel Teleporter names already carried over.
- New setting, **Close windows with E**, closes Teleport Logistics windows with E as well as Esc. It is on by default; turn it off in the mod settings if you prefer. E still types normally in text fields.
- Fixed a crash when selecting a blueprint that contains a Personnel Teleporter.
- Fixed Personnel Teleporters refusing to save a name, and showing no destinations, with "Move closer to the Personnel Teleporter" while you stood right at one. They now use the same reach as the other teleporter windows.
- Windows show their close keys the way the game shows a key in its prompts.
- Item endpoint buffers hold 256 items, up from 64. Routes move once a frame, so the buffer caps what one route can carry: 256 is over 400,000 items a minute on a 30 Hz dedicated server, enough for the fastest modded belts.
- Painting a teleporter or applying a skin no longer turns off its signal light and screen.
- Hub windows on large networks open and refresh with less work: a window now receives only the routes of the channel it shows ("Loading routes…" appears while they arrive), and the refresh interval slider runs from 0.5 to 2 seconds.

## 0.5.17

- Linux dedicated servers are now supported. The release includes a Linux server package, and the combined download on ficsit.app covers the Windows client and both Windows and Linux servers, so Satisfactory Mod Manager installs the right one. Tested on a Linux server with item routes, fluid routes and Personnel Teleporter travel from a Windows client.

## 0.5.16

- The Teleport Logistics tab icon in the build menu is now the same size as the game's own category icons.
- Item inputs now take items through the game's standard input step, so belt mods that run extra belt passes each frame, such as Hyperbelt, can feed them at the belt's full speed.
- Buffers on a route are moved every frame instead of 20 times a second, which removes a limit of 76,800 items/min per route.

## 0.5.15

- Fluid endpoints can now be dismantled while their buffer holds fluid. The fluid is thrown away, as it is when you dismantle a vanilla fluid buffer or pipe. Item endpoints already returned their buffered items to your inventory. Thanks to dodgeress84 for the request.

## 0.5.14

- Fluid endpoints are no longer held to 600 m³/min. The game limits every machine pipe port, and the transfer between pipe and building, to 600 m³/min, and 0.5.13 removed only the mod's own ceiling, so a faster modded pipe still stopped at 600. Fluid endpoints now take whatever their pipe carries, up to 6,000 m³/min. Tested at 1,200 m³/min on a Pioneer Pipelines Mk.5 pipe.
- Very fast modded belts are still limited to one item per frame for each input (about 9,000/min at 150 fps). That limit is the game's, and every building has it. Spread a faster line over several inputs on the same route: five inputs moved 45,000 items/min in testing.
- New setting, **Log endpoint throughput**, writes each endpoint's rate to `FactoryGame.log` once a second for troubleshooting.
- The mod settings page lists its options vertically instead of in one row that ran off the screen, and the window refresh interval is now a slider.

## 0.5.13

- Runs on Satisfactory 1.2.6 (CL520140) with SML 3.12.1. The 1.2.6 update crashed the game when a save with a Teleporter Hub or Personnel Teleporter loaded, and hid the highlight and E prompt on every Teleport Logistics building. Thanks to [Matt Fellows](https://github.com/MattFellows) for the fix.
- Endpoints no longer have a rate limit of their own. The 1,200 items/min and 600 m³/min ceilings matched a Mk.6 belt and a Mk.2 pipe, so they only ever held back faster belts and pipes added by other mods. An endpoint now moves whatever its connected belt or pipe carries. Buffers are unchanged at 64 items and 50 m³.

## 0.5.12

- Buildings no longer snap themselves onto the sign areas of other machines while being placed. The rear sign pads were built on the placement hologram as well as the building, and exist for wall signs to attach to.
- Travelling between Personnel Teleporters no longer freezes the game for around two seconds. Arriving landed in an area that was not in memory, so the engine stopped the game thread until it had streamed the destination in. A powered teleporter now keeps its own surroundings loaded, as the game's own portals do by staying linked.
- A journey takes 1.5 seconds nearby, rising to 3.5 across the map, with a floor under the portal's own transit time after one journey was seen to complete instantly.
- A stutter whenever a teleporter came into view. Every building loaded its map marker and signal material as it spawned, and a blocking load while the world is streaming flushes every package in flight. All of it resolves once now, before anything is in motion.
- Travel no longer searches every actor in the world to find a destination, and hub power draw is no longer rewritten every frame.
- Blueprint Designer copies no longer join the live network: they were writing channels into the save, moving real cargo, and taking a real building's routes with them when the designer was cleared. Buffered cargo is no longer saved into a blueprint.
- Dismantling the last endpoint on a route now frees the route name, which previously only a powered hub could do.
- Destination icons now appear. A lookup that failed while the icon database was still replicating was cached as the placeholder for the rest of the window's life.
- Sign icon search matches item and texture names, not just the authored icon name most icons lack.
- The sign icon grid scrolls as one list instead of paging two visible rows at a time.
- The Personnel Teleporter has a console on both sides, so it reads properly in the build menu and from either approach, and its nameplate sits on the console rather than on posts above it.
- Corrected three display faults: the hub console sampled its glyph a quarter turn out, square icons were stretched onto rectangular screens, and hazard stripes flattened out on the two widest buildings.
- Customizer patterns apply to all six buildings, as the documentation already described.
- Release packaging refuses an archive older than the sources it claims to contain, so a partial rebuild cannot re-ship a previous build's binaries.

## 0.5.11

- Tier 9 costs and the Personnel Teleporter recipe use Time Crystal, replacing the discontinued Quantum Crystal at the same amounts.
- Closed the tops of the twin delivery rails on the item endpoint roofs, and the hub console frame built from the same helper.
- Building bodies use the rough metal surface at stock detail tiling, rather than the painted composite that read flat beside stock machines.

## 0.5.10: first public release

- Six buildings: `Item (In)`, `Item (Out)`, `Fluid (In)`, `Fluid (Out)`, Teleporter Hub and Personnel Teleporter, unlocked at Tier 5 Teleport Logistics and Tier 9 Teleport Personnel Transport.
- One display name per building carries the build menu, look-at panel and use prompt alike. The configure window keeps the descriptive Item Teleporter and Fluid Teleporter headings.
- Hovering an endpoint shows the channel and route it is wired to, and names the building only when you have given it a name of your own.
- Separate Teleport Logistics and Teleport Personnel map categories.

## Earlier versions

0.5.10 is the first public release. Versions 0.3.2 through 0.5.9 were internal development builds and were never published. Their dated engineering records ship in the source and publication kit archives.
