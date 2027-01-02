# Channels and routes

- A **route** is the connection. Whatever goes into the inputs on a route comes out of the outputs on it. A route is for items or for fluid, never both. You make one by typing a route name on a teleporter and applying.
- A **channel** is a folder of routes. It moves nothing by itself. There is always one called Default, and each Teleporter Hub you build adds one with the hub's name.

| Input | Output | Connected? |
| --- | --- | --- |
| Default / `iron-plates` | Default / `iron-plates` | Yes |
| Default / `iron-plates` | Default / `copper-sheets` | No, different routes |
| Default / `iron-plates` | North Coast / `iron-plates` | No, different channels |
| Default / no route | Default / no route | No, a channel alone connects nothing |

The **endpoint label** is only that teleporter's own name. It doesn't connect anything.

Nothing else wires endpoints together: no cables, no line of sight, no distance limit.

## The Default channel

Every endpoint starts on **Default**, which needs no hub and no power. If you never build a hub, you never need to think about channels at all: give a pair the same route name and they are connected.

![The route list, narrowed by a search](images/ui-search.png)

## Naming routes

Press **E** on an endpoint, choose a route from the list or type a new name under **Route name**, and apply. **Apply changes** stays greyed out while the route name or the label is empty. The picker searches as you type, which is what makes a large network usable.

Route names are scoped to their channel, so `overflow` on Default and `overflow` on a hub channel are different routes. Pick names that say what the cargo is or where it goes. `plates-to-sink` beats `route 4` when you come back in a month.

Each channel supports up to **256 routes**.

## Reassigning an endpoint

Changing an endpoint's route takes three steps, deliberately:

1. **Disable** the endpoint. It stops accepting and sending.
2. **Empty the local buffer.** Item endpoints let you take the buffered items into your inventory. Fluid endpoints have a flush that discards the buffer, which asks for confirmation.
3. Pick the new channel and route, and re-enable.

The buffer step matters. Cargo sitting in a buffer belongs to the route it arrived on, so an endpoint with anything in its buffer cannot change route until you take or flush it.

![A disabled endpoint, ready to be emptied and moved to another route](images/ui-reassign.png)

![The question asked before a fluid buffer is flushed](images/ui-flush.png)

## Fluid routes and fluid type

A fluid route carries one fluid type at a time. The route adopts a type from the first fluid sent and keeps it until the route is emptied.

To change what a fluid route carries, every endpoint on it must be disabled and its buffer empty. Select the route in a powered Teleporter Hub and use **Reset empty fluid route**; the button stays greyed out until every endpoint qualifies. A hub can do this for its own channel and for Default routes alike.

Without a hub, assign the endpoints to a new route name instead. A route created fresh carries no fluid type.

A connected pipe still holding the old fluid re-pins the route the moment an endpoint is re-enabled, so drain or repurpose the pipes first.

A route stays in the list after its last endpoint moves to another route. Dismantling a route's last endpoint removes it. The limit of 256 routes per channel counts stored routes, not only those currently carrying cargo, and a powered hub can delete any route that has no endpoints attached.

## Renaming and pausing

With a [hub](Hubs) you can rename a route in place, so every endpoint on it follows, move it to another channel, and pause a route to stop traffic without visiting each building. Without a hub, renaming means reassigning each endpoint individually.

## Copying a route

Copy and paste an endpoint's settings as with any other building, and the route goes with them. Endpoints in a blueprint keep their route too.

## What a route does not do

- No filtering. An output receives whatever the inputs on its route send.
- No storage. Buffers smooth belt timing; they are not a warehouse.
- No priority. Multiple outputs share what is available rather than ordering themselves.
