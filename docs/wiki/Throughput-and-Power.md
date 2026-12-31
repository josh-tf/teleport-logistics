# Throughput and power

![Fluid (In) and Fluid (Out) on pipes](images/fluids.png)

## The numbers

| | Rate | Local buffer | Power |
| --- | --- | --- | --- |
| Item endpoint | whatever its belt carries | 256 items | none |
| Fluid endpoint | whatever its pipe carries | 50 m³ | none |
| Teleporter Hub | not applicable | none | 5 MW |
| Personnel Teleporter | not applicable | none | 50 MW at each end |

Endpoints have **no rate limit of their own**. What you actually get is whichever of these is smallest:

- what your connected belts or pipes can carry,
- what the supply side can produce,
- what the receiving side can take away.

A Mk.6 belt delivers 1,200 items/min through an endpoint and a Mk.2 pipe 600 m³/min. A Mk.1 belt delivers 60, and no setting will change that. If a mod gives you faster belts or pipes, endpoints keep up with them, up to two ceilings:

- **Items: one item per frame per belt.** The game hands a building at most one item per frame from a belt, whatever the belt's speed, so one input tops out at your frame rate × 60 (about 9,000/min at 150 fps). Every building in the game has the same limit. A 30,000/min modded belt needs four or more inputs on the route to be used in full. [Hyperbelt](https://ficsit.app/mod/Hyperbelt) belts are the exception: they run extra belt passes each frame and inputs take from every pass, so one input keeps up with a Hyperbelt line. A Hyperbelt Flux carries up to 240,000 items a minute (Hyperbelt 0.10.0), and the 256-item buffer carries that even on a 30 Hz dedicated server.
- **Fluid: 60,000 m³/min per endpoint**, as fast as the fastest Hyperpipes tier.

Each endpoint has one belt or pipe port, so to move more than one belt or pipe's worth, put more inputs and outputs on the same route.

## Why endpoints need no power

Item and fluid endpoints have no electrical connection at all. This is a deliberate design choice: your logistics should not fail because of a brownout somewhere else. Only the optional hub and the Personnel Teleporters draw power.

## What the buffers are for

Each endpoint holds a small local buffer of 256 items or 50 m³ (routes move once a frame, so 256 lets one route carry over 400,000 items a minute on a 30 Hz server). They exist to smooth the timing mismatch between a belt arriving in bursts and a route sending continuously.

They are **not storage**. A buffer that sits full tells you something: at an output, the receiving belt cannot keep up; at an input, the route has nowhere to put the cargo.

## Merging and sharing

Several inputs on one route merge their cargo into it. Several outputs on one route share whatever is available, and an output that is backed up is skipped so it cannot stall the others.

There is no priority system and no filtering. If you need one output to win, give it its own route.

## Scaling up

Each channel supports up to **256 routes**. Past that, add a hub for another channel, or consolidate: one route carrying mixed cargo to a sorting area is usually better than many thin routes, because items keep their order and state through a route.

For a large network, a [hub](Hubs) pays for its 5 MW in search time alone.

## Interface cost

If a very large network makes the endpoint or hub window cost you frames, raise the **window refresh interval** in the mod settings. See [FAQ](FAQ). It changes how often an open window re-reads the network, and nothing about transport.
