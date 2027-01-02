# Open Goffstown changelog

## January 2, 2027

### Town-wide woodland and driving fixes (version 0.3.0)

Mapped woods now have a mulch floor, dense roadside vegetation and sparser interior growth across the central map and all 122 streamed tiles. More than 1.5 million new trees, saplings and shrubs stream in groups. The new beeches stay steady in the wind, and shrubs still move. Launch with `-NoWoodland` to hide the extra plants while keeping the forest floor.

The chase camera follows the car more closely on joined clients. Riders recover from missing outfit updates, and walking after exit no longer depends on the car's position. The flashlight switches off while seated.

## December 31, 2026

### Water and bridges (version 0.3.0)

Glen Lake, the Merrimack and Piscataquog rivers, streams, brooks and every mapped pond are now in the game, and the bridges missing from the lidar terrain are built again. Water comes from the town's GIS (543 ponds, 42 river and 19 stream areas, about 6,000 mapped brooks). The lidar already holds the water level, so each surface sits at the true level and the bed is cut below it: up to 3 m in the lake, 1.3 m in rivers, 0.5 m in streams and 25 cm in brooks, deeper away from the shore. Surfaces are flat, translucent and cheap: a few thousand triangles per tile. Each of the 153 mapped bridges gets a deck that meets the road at both ends, with parapets and a girder underneath. Roads, lines and paving no longer run over a bridge. Depths follow the state's surveyed contours where they exist: Glen Lake reaches about 15 m, as in real life, and Uncanoonuc Lake and the Piscataquog River follow their surveys. Unsurveyed water uses estimated depths. The flashlight no longer blows out the model in your hand. You can walk through the water for now; swimming and its animations are planned, as are boats and fishing.

### Whole-town map (version 0.2.0)

![Roads and buildings across all of Goffstown](../images/town-map.png)

The map now covers all of Goffstown: 123 one-kilometre tiles of terrain, buildings, driveways, sidewalks, trees, power lines and mailboxes built from the town's GIS and USGS lidar. Hills above 356 m (the two Uncanoonucs) are supported through a per-tile elevation base. Roads now carry painted lines: a double yellow centre line where the road is wide enough for two lanes, and white edge lines. Mailboxes are placed for about 4,900 more addresses; around 420 addresses on streets the town's centerline layer does not name are left without one. The tiles stream in as you move, as before.

### Carport paving

The paving under the 1 Tibbetts Hill Rd carport now uses the same grainy asphalt look as the driveway in front of it, instead of a flat dark color. It is laid on the ground as one surface, so there is no step up from the driveway.

## December 30, 2026

### Position command

Type `/pos` in chat to see where you stand: world X, Y and Z in centimeters, your facing and the terrain tile. It also copies the line to your clipboard, and is meant for placing things on the map exactly.

### 1 Tibbetts Hill Rd

The corner house at the Tibbetts Hill bend is now a modeled cape instead of a plain shell: white clapboards and navy shutters, a hip-roofed west wing with a ribbon of windows, an entry portico with a dormer above it, an outside brick chimney and an open carport on the east side. Detailed houses in other terrain areas now appear and disappear with their tile. The corner now has a mossy fieldstone wall with shrubs on top, the navy fence along Center St, the hydrant, bollard and stop sign, and several large trees around the lot. The wall, shrubs and fence are set piece by piece on the terrain, so they follow the slope instead of floating, and the stop sign's back no longer flickers.

### Draw distance slider

Settings > Graphics now has a Draw distance slider from 100 m to 1500 m in 50 m steps, plus Unlimited. Trees, houses and props in the streamed terrain areas disappear beyond the chosen distance, which helps older laptop graphics cards. Low is 300 m, Medium 600 m, High 1200 m and Full is Unlimited. Existing saved settings are converted from the old four-step distance. Collision and game simulation are unchanged.

### Town map

Press M in AleneTown to open a full-screen map of all seven terrain areas. Drag to pan, use the wheel to zoom, and press Space to find yourself. Street names appear as you zoom in, and hovering over a mailbox shows its address. Mountain View Middle School and other players are marked. Press M or Esc to close.

### Give items and spawn vehicles

In solo play or as the host, use `/give hammer` to put a hammer in your inventory or `/spawn bike` to create a new bike nearby. Add a player name first to target someone else, as in `/spawn Player1234 q5`. Use `/spawn ladder` to leave a pickup on the ground. Type a few letters, choose with Up or Down, then press Enter.

### Power lines across the expanded map

Roadside poles and wires now load with the surrounding terrain all the way to Mountain View. The steel transmission towers continue south along the clearing west of Alene Lane.

### Teleport by address

Type /tp followed by a street number to see up to five matches. Use Up and Down to choose, Tab to fill in the address, or Enter to travel. Try /tp 1 ti for Tibbetts Hill Road or /tp mms for the school entrance. Hosts can add a player name before the destination. Travel is available on foot outside events.

### Neighborhood mailboxes

Look for 395 more numbered mailboxes along the roads and driveways around Alene Lane and Mountain View. The original 14 Alene Lane boxes stay in place. New posts appear as players approach, and a knocked-down box stays down for the session.

### Mountain View exterior

The middle school now has red brick walls, shallow gables, paired classroom windows and a curved green entrance gallery. The rear wings have separate window patterns, service doors, vents and a chimney. The interior remains closed.

### School parking

Drive into the main lot at Mountain View. The local preview adds mapped parking surfaces, pedestrian paths and minimap coverage to the six new areas. The main lot has estimated stall lines, three marked accessible spaces, hatched access aisles, left-turn arrows and a painted crossing.

### From Alene Lane to Mountain View

The local map preview now extends to Mountain View Middle School. Nearby terrain, streets, driveways, building shells and trees load as you travel. The minimap follows you across the neighborhood.

## December 29, 2026

### Leaf blower

A leaf blower hangs on the back wall of the 62 Alene garage, a couple of meters along from the ladder. Right click to pick it up, put it in your hands from the hotbar, then left click to switch it on and off. While it runs, it blows air that shoves other players, bears and loose props in front of it. Switching items or dropping it turns it off.

### Midnight Mission to Mountainview

Every server event now opens with a big 3, 2, 1 on every player's screen, fading in and out, under the name of the event that is starting. A new server event in the host's Server events list. It sets the town clock to midnight, gives every player a flashlight and moves everyone to the driveway at 62 Alene Lane. Cancelling it restores the earlier time. There are no objectives yet. Headlights now sit in the real lamp positions on the Q5, aim slightly down and are softer and dimmer. Close in, a bear reaches for you with one of two grabbing animations, picked at random. Three slow, red-eyed False Bears stand still until you come within about 28 m, then chase whoever is closest. They now prowl between the driveway and Mountainview. They turn and walk heavily toward the nearest player on foot, feel their way round walls and trees, and can get stuck or wander off course. A bear that reaches you sends you back to the driveway. The first player to reach Mountainview wins. When the event ends the bears vanish, the clock returns and every player is put back where they stood when it began.

### Bike headlight and brake lights

Bikes now have a single headlight. Every vehicle has red tail lamps that glow dimly while the headlights are on and shine bright while you brake or hold the handbrake, even with the headlights off.

### Chat commands

Press / to open the chat box with the slash already typed, ready for a command. While the box is open, Up and Down step through what you sent before, and Down past the newest brings back what you were typing.

### Drop items

Press E (or press in the right stick on a controller) to drop one of the item in your hand on the ground in front of you. Anyone can pick it up with a right click. Both keys can be changed in Settings.

### Time of day

The host can type `/timeset 2100` in chat to set the time in 24 hour format (also `21:30` or `21`). The sun follows the clock, setting at 18:00 and rising at 06:00, and from dusk to dawn a dim blue moon lights the ground with a dark sky. Everyone in the session sees the same time. The clock stays where it is set. Street and house lights do not turn on yet.

### Ladder

A ladder hangs flat along the back wall of the garage at 62 Alene Lane. Right click to take it. With it in hand, left click leans it against the wall, fence or roof edge you aim at. It extends in full-size sections to reach just above the top edge of the wall you aim at, up to thirteen metres. Right click a placed ladder to climb, W and S to go up and down, and step off at the top onto the roof. Left click a placed ladder with empty hands, or a ladder in hand, to take it back.

## December 28, 2026

### New motorcycle

The sport bike is now a detailed motorcycle model with real spinning wheels, replacing the simple shapes. Right-click boarding for the bike only works within about two metres, instead of reaching across the yard.

## December 27, 2026

### Controller support

Walk, look, drive and use items with a gamepad. On foot: left stick moves, right stick looks, A jumps, B crouches, X interacts, Y switches view, right trigger uses the held item, left trigger aims, L3 runs, the bumpers change item, D-pad up rights the car, down sends it home, left toggles the lights and right opens the character screen, and Start opens the menu. Driving: right trigger accelerates, left trigger brakes and reverses, the left stick steers, A is the handbrake, X exits, Y switches view, and the bumpers zoom the chase camera. Chat still needs a keyboard.

### Player list and clearer chat

Hold Tab (or Back / View on a controller) to see everyone connected to the session. Both buttons can be changed under Settings, Controls. The chat box no longer covers the latest messages while you type.

### Scope zoom, longer shots and team glow

Hold right mouse to aim and scroll to switch between 2x, 4x and 8x. Release to return to your previous view. Paintballs fly faster and reach up to 180 meters, with a short colored trail. Protected players pulse red or blue across their body.

### Paintball bases and respawn protection

Red starts at 62 Alene Lane and Blue in the driveway at 54. A tag sends you back to your base. A pulsing team glow and countdown show when you are protected for five seconds.

### Paintball flight and two-handed aiming

The Classic M4 replaces the placeholder. Players hold it with both hands. Paintballs take time to arrive and drop as they fly, so lead moving targets. Inactive multiplayer windows reduce rendering work while the host keeps running.

### Live paintball scoreboard

Host a LAN game and choose Server events from Escape. Select Paintball in the new window and choose Start Paintball. During play, a scoreboard shows both team totals, your team and the target. The final score stays up for six seconds.

### Temporary paint splatter

Paintballs leave team-colored splashes that fade away within six seconds. Ending the round clears any remaining paint.

### Server events and paintball trial

LAN hosts can open Server events from Escape and start or cancel a paintball round. Gather at least two players on foot. Use the primary action to tag the other team. The first team to five hits wins, and everyone gets their usual held item back.

### Remember my player name

Open Settings from the main menu or Escape, enter a player name and choose Save name. The game remembers it on this computer across updates. Your saved name takes priority over the launcher name.

### Sport bike

Two single-seat sport bikes are parked beside the Q5 in the driveway at 62 Alene. Get on from either side. It reaches about 2.5 times the buggy's flat-road speed and throws the rider clear in a rollover.

### Town minimap, chat and multiplayer rides

The north-up minimap shows streets, buildings and nearby players in cyan. Choose Move minimap from the Escape menu and click to save the position, or press Escape again to cancel. Chat messages, typing and command hints use larger text. Press Enter to chat with everyone in the session, Enter to send or Escape to cancel.

Type / in chat and use Tab to complete commands. The host can use /treecollision off or on. Trees block movement by default.

Fixed parking damping on remote cars, made empty seats accessible from either side and gave the floor at 62 Alene a stable network identity. Joined players now receive the server-selected exit position and discard old movement when getting out.

### 62 Alene Lane, enterable

62 Alene Lane is now modeled as a real house you can walk through: porch, first floor, a lowered family room over the basement, a garage under the west wing, a rear deck and a finished attic. Doors open, the sliding glass door slides and the garage doors roll up. The ground around the house was reshaped to match the real lot, and the driveway meets the garage floor.

The house is solid: hitting its walls only thuds. Cars step out onto open ground, the parking brake and extra drag hold an empty car on a slope, and a right click that gets you out of a car no longer gets you back in.

### Range Road homes

10, 20, 21 and 31 Range Road now have their own colors on the colonial shell.

### Turn the character in 3D

The Character screen shows the outfit as a live model on the window background. Drag to turn it and use the mouse wheel to zoom.

### Peels, a walking banana

Peels is a full curved banana with a stem, a peel flap, a face and bare yellow limbs, wearing brown shoes. Its skin has textured detail, including freckles and creases. It sits with its legs stretched forward in the buggy.

### Third-person camera zoom

Use Page Up, Page Down or the mouse wheel to zoom the follow camera while walking or driving.

### Workshop character preview

Open Character from the menu or press K. Selecting a portrait equips the outfit immediately and saves it for future sessions. Workshop also appears when selected from a vehicle.

The Character previews have a colored backdrop. Press Escape to close Character or Settings. During key rebinding, Escape cancels the binding first.

Workshop’s run animation stays with the player’s collision capsule.

Workshop fits the player capsule and has poses for crouching, crouch walking and riding in vehicles.

Workshop sits lower in the Q5 and buggy and keeps its elbows closer to the body.

## December 26, 2026

### Launcher 1.1.0 preview — smaller game updates

The launcher can reuse game data even when it moves inside a large archive. It checks downloads before replacing files and keeps local saves when cleaning up old game files.

### 0.1.2 — Graphics presets and in-car settings

The shimmering map edge appears within about 180 metres and uses a single surface to reduce graphics work up close. The invisible barrier stays active at all distances.

Press Escape while driving to open Settings. Under Graphics, choose Low for a laptop, Medium, High or Full, or use Custom to tune individual settings. Apply and save stores graphics, controls and key bindings under your Windows account so they survive game updates.

Fixed a shader error that made utility poles appear gray in the Windows build.

### 0.1.1 ? A steadier chase camera

Third-person driving now keeps the horizon level and softens bumps while following turns. First person still follows the seat.

### Camera recovery after a rollover

The camera moves outside while the vehicle is overturned. After recovery it returns to the selected view. Driver and passenger views use the seat position on the vehicle so the camera stays above the dashboard.

### Q5 driving views and paint

The driver sits higher and farther back from the wheel. Switching views moves the camera behind the car in solo and hosted games. The silver finish is darker in daylight.

### Revised Q5 exterior

The driveway Q5 now has a more rounded roof, sculpted wheel arches, five-spoke wheels, wraparound lamps and a revised grille. The wheelbase and driving controls are unchanged.

### A silver Q5 in the driveway

A drivable 2019 Q5 replaces the sports car at 62 Alene Lane. It has a new body, split-spoke wheels, a higher driving position and revised acceleration. The off-road car is still parked by the mailbox.

### Settings, LAN games, driving together and ten more houses

A settings screen now covers mouse inversion, run by default and every key binding. Hosted games announce themselves on the local network, and the menu lists them. Players carry name tags. Driving works across the network: the driver steers a car the server owns, passengers can look around, a rolled car rights itself, and the view leaves the cabin while the car is on its side. Houses 37, 41, 43, 65, 71, 82, 83 and 93 Alene Lane now have their own colors and layouts, the 62 Alene Lane yard has real oaks and aspens, scanned mulch, and the roadside mailboxes at 37 and 41 moved off the pavement. The game has an icon.

Under the hood: trees are Nanite instances and the yard trees now join the same instanced stands as the woodland, which is the base for covering the whole town.

## December 24, 2026 (later)

### Power lines, yards and a way to ship it

Utility poles from the town's pole data now line the roads, joined by sagging wires, and a double-circuit steel transmission line crosses the woods west of Alene Lane. 62 and 59 Alene Lane gained mulch beds, boulders, real shrubs and a mown lawn with a turf texture. The porch steps are gone and both porch ends have railings. The 62 mailbox moved to the driveway.

Multiplayer grew up: a version check on join, a server console (list, kick, ban, say), punching knocks other players down without killing them, and the cars use networked physics prediction. There is now a main menu with Play, Host (LAN), Join and Credits, and tools that package the game and publish GitHub releases that a launcher updates by downloading only changed chunks.

## December 24, 2026

### A car on Alene Lane

An off-road buggy waits by the mailbox at 62 Alene Lane. Walk up, right-click to get in, then drive with WASD, Space for the handbrake and H for headlights. V switches between the chase camera and the driver's seat, and the view swings back to face forward when you stop moving the mouse. F or right-click gets you out. Walk up to the driver's (left) side to drive, or the passenger (right) side to ride along.

- The map edge is now a thick wall with a shimmering northern-lights curtain, so a fast car cannot slip through it.
- Driving is local for now. Handling, scale and the starting pull on slopes are still being tuned.
- There is no driver figure in the seat yet, no engine sound and no crash damage.

### Pick it up, swing it, break it

You start with empty hands. A bat, a hammer and a flashlight lie in the house at 62 Alene Lane. Right-click a glowing item to pick it up, choose it from the hotbar with 1 to 6 or the mouse wheel, and left-click to use it. With nothing in hand you punch.

- Strikes dent things first, then break them with debris and sound. Windows shatter at a touch.
- Hold Ctrl or C to crouch (the camera lowers; the body pose is still to come).
- The server owns the inventory and decides what breaks, so the same rules will carry over to online play.

### Mailboxes, trees and a sturdier house

Fourteen houses on Alene Lane now have a mailbox with their street number, and 1,605 trees fill the woods. In the house, the attic stairs have treads and risers, the roof holds you up, and breaking a wall now removes its siding too. The character is also a little smaller.

## December 23, 2026

### Inside Building 6040

Clapboard siding, divided windows, a chimney and a covered entry frame the first furnished house. Step inside to find a hearth, a kitchen and dining area, then head upstairs to the bookshelves, writing desk and bedroom. This is an original layout for the game.

![Blue two-story house with white trim and stairs rising from the driveway.](images/2026-12-23-porch.png)

*The covered entrance from the driveway in AleneTown.*

![A green sofa and striped rug facing the brick fireplace in the living room.](images/2026-12-23-hearth.png)

*The first furnished room, looking toward the hearth.*

### From the driveway to the second floor

Walk, run and jump in first person. In the local AleneTown preview, climb the front steps of Building 6040, press E to slide the door open and try the gold light switch just inside. The two-story interior is an original prototype.

## December 22, 2026

### Town GIS preview

AleneTown follows municipal outlines for streets, driveways, buildings, decks and outbuildings. The local preview combines mapped tree locations with estimated woodland. Rooflines and tree shapes remain provisional.

### The first houses on Alene Lane

AleneHomes adds 15 simple house shells and connecting driveways. The 2025 aerial guided placement. Roof shapes, heights and paths beneath trees are estimates. The map now shares its ground and road materials with Play sessions.

### Grass, soil and exposed rock

AleneGround replaces the grid with varied grass tones, soil along the gravel shoulders and rock on steeper slopes. These colors are estimates based on slope and distance from the road.

### Smoother gravel shoulders

AleneEdges follows the shoulder contour between terrain grid points. Compare the entrance, side street and turnaround with AleneSurface to see the rounded edges.

### Asphalt and gravel preview

Open AleneSurface to compare darker asphalt, fine aggregate and gravel shoulders with the original AleneRoad map. Both use the same terrain and road geometry.

### Following the pavement

The first road pass follows Alene Lane from the northern junction past the side street to the turnaround. We used August 2025 USDA aerial imagery to trace the pavement and estimated its path beneath the trees.

### Alene Lane takes shape

Our first landscape covers 1,008 meters on each side. It follows USGS elevation data, with a starting point near the north end of Alene Lane. We reopened the saved map and checked 1,681 ground heights against the source heightmap. All matched within one centimeter.

### Starting on Alene Lane

Our first goal is to walk one familiar street, from the slope of the pavement to the rooflines between the trees.

- Set up a shared Unreal Engine 5.8.4 project for the game, editor and dedicated server.
- Planned local exploration and online play on the same map.
- Created a register for terrain, roads and building data.

> **Up next** Test walking and joining a session on a temporary map, then check the terrain against real elevations.
