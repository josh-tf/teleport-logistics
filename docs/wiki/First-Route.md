# Your first route

You need Tier 5 and about five minutes.

## 1. Unlock

Unlock **Teleport Logistics** at Tier 5 in the HUB terminal.

100 Circuit Boards · 100 Reinforced Iron Plates · 200 Cable

That unlocks the four item and fluid endpoints and the management hub, all in the **Teleporter** build category under the subheading **Teleporter Network**. To have them in the **Logistics** tab instead, turn on **Show in the Logistics build menu tab** in the [mod settings](Multiplayer-and-Dedicated-Servers#mod-settings-are-per-player).

![The Teleport Logistics milestone icon](images/milestone-logistics.png)

## 2. Build the pair

Place an **Item (In)** where your cargo comes from and an **Item (Out)** where you want it. They can be any distance apart, on opposite sides of the map if you like. Neither needs power.

The build-menu tiles read `Item (In)` and `Item (Out)`; the same short names appear when you look at a placed building. You can tell them apart from a distance: the **In glows blue and has a dish**, the **Out glows amber and has a mast**. Arrows point the way the cargo goes.

![Item (In) with blue lights and a dish, and Item (Out) with amber lights and a mast, each on a belt](images/items.png)

## 3. Name the route

Press **E** on the input. Leave the channel as **Default**, type a name under **Route name** at the bottom left, and apply. Then press **E** on the output and give it the **same** route name.

The route is the connection, and a channel is only a folder of routes, so being on the same channel is not enough: both ends need the same route too. `iron-plates` or `sink-feed` works well. Route names are per channel, so you can reuse a name on a different channel later.

![The endpoint window with a new route name typed in](images/ui-new-route.png)

## 4. Connect belts

Feed the input with a belt and run a belt from the output into your factory. Cargo starts moving as soon as both ends share a route and the input has something to take.

## 5. Watch it work

Both windows show a local buffer. The input fills as it accepts cargo and drains as it sends; the output does the reverse. A buffer sitting full at the output means your receiving belt cannot keep up, not that the route is broken.

![The window of an Item (Out) at work, with its route and what is in its buffer](images/ui-item-out.png)

## Fluids

The fluid pair works the same way with pipes, with one rule: a fluid route carries one fluid type at a time. Send only Water on a route, or only Fuel. To change what a route carries, empty it first. See [Channels and routes](Channels-and-Routes).

## What next

- More than a handful of routes? A [hub](Hubs) gives you named channels and one window for the lot.
- Wondering what it can actually push? [Throughput and power](Throughput-and-Power).
- Something not working? [FAQ](FAQ).
