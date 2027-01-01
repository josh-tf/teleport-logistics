# Multiplayer and dedicated servers

## Install the same version everywhere

The host and every client must run the **same mod version**. A mismatch is the single most common cause of odd behaviour, and it will not always announce itself clearly.

## Supported targets

| Target | State |
| --- | --- |
| Windows client, Steam | supported |
| Windows client, Epic | supported |
| Windows dedicated server | supported |
| Linux dedicated server | supported (since 0.5.17) |

The release ships a Windows client package plus Windows and Linux dedicated-server packages. The combined archive on the mod page contains all three, and Satisfactory Mod Manager picks the right one.

Linux dedicated servers were tested with item routes, fluid routes and Personnel Teleporter travel from a Windows client.

## How it behaves in multiplayer

The host owns the network. Route assignments, channel membership and transport all happen on the host and replicate to clients, so what you see in a window is the host's state.

Actions taken from a client, such as naming a route, enabling an endpoint, taking buffered items or flushing a fluid buffer, are sent to the host to perform. A client cannot desynchronise the network by clicking faster than the host can answer.

Map markers are created by the host, so every player sees the same ones. The host chooses which to show, and how many, under **Map markers** in any teleporter window or in the mod settings.

## Mod settings are per player

The settings under **Mods > Teleport Logistics** in the pause menu are **client-side only**, except the map settings, which count on the host:

- **Window refresh interval**: how often an open window re-reads the network, from 0.5 to 2 seconds (default 1). Your own changes show without waiting for it.
- **Show route when looking at a building**: the channel and route line in the look-at panel. On by default.
- **Confirm before flushing fluid**: the confirmation step on a fluid flush. On by default.
- **Log endpoint throughput**: writes each endpoint's rate to the log once a second. Endpoints run on the host, so only the host's setting has any effect. Off by default.
- **Close windows with E**: E closes the mod's windows, as Esc does. It still types in text fields. On by default.
- **Show in the Logistics build menu tab**: puts the buildings at the end of the game's Logistics tab instead of their own Teleporter tab. Off by default.
- **Map settings**: which teleporters have a map marker, and the most to show (5000 by default). They apply to everyone in the game.

Deliberately absent: anything that affects transport, buffer sizes, power draw, the route ceiling or travel timing. Those are compile-time constants precisely because SML writes settings per client. Exposing a gameplay number would let one player's client disagree with the host about how the world works.

## Dedicated server setup

Install the server package into the server's mods directory alongside SML, exactly as for any other SML mod, then install the matching client package for everyone connecting.

Nothing in the mod needs server-side configuration. To change the map settings, edit `FactoryGame/Configs/TeleportLogistics.cfg` on the server while it is stopped. The server writes that file the first time it runs with the mod.

## Before you commit a save

This is a pre-1.0 release and full retail multiplayer, progression and save-reload acceptance is still being completed. **Keep a backup of any save you care about.**
