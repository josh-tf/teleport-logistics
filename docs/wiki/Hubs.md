# Hubs

A **Teleporter Hub** is optional. Logistics work perfectly well on the Default channel with no hub anywhere on the map. A hub earns its 5 MW once your network outgrows what you can remember.

![The Teleporter Hub](images/hub.png)

## What it adds

- **A named channel.** Routes grouped under a name of your choosing, separate from Default.
- **A network icon.** Give the hub an icon and its Personnel Teleporters show it on their arch, beside the hub's name.
- **A home for Personnel Teleporters.** They can be listed under a hub; see [Personnel Teleporters](Personnel-Teleporters).

## The window

One list holds the channel's routes, then the Personnel Teleporters assigned to the hub, with their icon, position and whether they are ready. One search covers both.

![The hub window: routes first, then the hub's Personnel Teleporters](images/ui-hub-list.png)

Click a route to open it. Under it are its endpoints, with their coordinates in metres and what each has buffered, 32 to a page, and its controls:

- **Rename.** Every endpoint on the route follows.
- **Move to another channel.** Every teleporter on the route moves too, and nothing has to be emptied. Afterwards that channel's hub manages it.
- **Pause** and **Resume.** Stop traffic on a route without visiting each building. Its inputs stop taking items and fluid in, and its outputs empty onto their belts and pipes. Each teleporter keeps its own enabled or standby setting.
- **Clear buffers.** Empty every teleporter on a paused route at once, after a confirmation. This destroys the items or fluid they hold; belts and pipes are untouched.
- **Reset empty fluid route.** Clear the fluid a route has adopted, once every endpoint on it is disabled and empty.
- **Delete unused route.** Remove a route no endpoint is attached to. Only a hub can do this.

![A route opened in the hub window, with its endpoints and controls](images/ui-hub.png)

A hub manages its own channel and Default. Other hubs' channels are shown, but only to look at.

## Power

The hub draws **5 MW** and stores no cargo.

Cutting its power disables **management, not logistics**. Routes keep moving cargo while the hub is dark; you simply lose the window until power returns. This is deliberate: a brownout should not strand your factory's supply lines.

![The window of a hub without power](images/ui-hub-unpowered.png)

## Channels

Each hub provides one named channel. Endpoints choose a channel when you set their route, so an endpoint belongs to Default or to a hub's channel, not both. A powered hub manages Default routes too, which is why it is the recovery path for a network that never built one.

A hub cannot be dismantled while endpoints use routes on its channel. Move those routes to another channel, or reassign or dismantle the endpoints, first.

Use channels to separate concerns rather than to subdivide arbitrarily: a channel per factory complex, or one for bulk feedstock and one for finished parts, keeps the pickers short.

## Hubs in blueprints

Name a hub and set up its routes in the Blueprint Designer, and every copy you place gets a channel of its own with those routes, and the blueprint's endpoints already on them. The channel takes the hub's name, with a number added if that name is taken.

## When you do not need one

If you have a handful of routes with obvious names, Default is simpler and free. Build a hub when searching a list would be quicker than walking to the building.
