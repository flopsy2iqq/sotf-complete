# Features

Everything sotf-complete is meant to do, and how far it is. The names in `code` are the switches in `sotf-complete.ini`: each one is `on`, `off` or `auto`.

**In co-op** says who needs the mod:

- **you**: it changes only your own picture, sound, interface or speed. It works for whoever has the mod, and nobody else notices.
- **host**: it changes the shared world. It runs in single player and on the host, and the other players see the result without the mod.

**Cost** is time per frame, measured in the game. **Status** is one of these:

| Status | Meaning |
|---|---|
| planned | not written yet |
| written | written and checked against the game's files, not yet tried in the game |
| works | tried in the game, with the version it was tried in |
| dropped | not possible, or the game already does it well; the table says why |

## Sound

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `indoor_muffle` | Rain, wind, thunder, forest and running water are quieter and duller indoors, depending on how closed the room is: an open door or window lets them in again, a tent holds little back. | you | not measured | written |
| `roof_rain` | Rain drums on the roof above you, on wood, cloth or metal, louder the harder it rains and quieter with another floor above. | you | not measured | written |
| `thunder_delay` | Thunder arrives after the lightning, three seconds for each kilometre and six at most. | you | not measured | written |
| `wall_muffle` | Voices, steps, fires, traps and radios behind a wall, a closed door or a hill are duller than in the open. A tree does not count. | you | not measured | written |
| `room_echo` | Your steps, tools and shots have a short echo in a house, longer in a larger room. Caves and bunkers keep the echo the game gives them; tents and open land have none. | you | not measured | written |
| `storm_house` | In a strong wind a wooden house creaks now and then and a tent flaps. | you | not measured | written |
| `wildlife_hush` | Birds, frogs and insects fall silent in rain and when a cannibal or creature is near, and come back little by little. The game itself already changes them between day and night. | you | not measured | written |
| `cooking_cues` | Meat and fish on a fire sizzle louder as they cook, and you hear when they are done, about to burn and burnt. As a guest you hear what the game plays: only the host knows the times. | you | not measured | written |
| `inventory_world_sound` | The world stays audible while the inventory is open. | you | none | dropped: the game already does it. Opening the inventory changes no volume, snapshot or time, and the listener stays with the player. |

## Light and picture

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `cave_eyes` | Eyes adapt in caves within seconds: what is close can be made out without a lamp, and caves stay dark. Off by default until it has been seen to work in the game. | you | not measured | written |
| `night_mood` | Moonlit nights in which trees, water and the ground around you can be made out; darker without a moon or in a storm. Off by default: the nights of the game are dark, and they stay so. | you | not measured | written |
| `better_lighter` | Lighter, torch and flashlight reach further and end softly; the lighter's violet light shows colours again. | you | not measured | written |
| `living_fire` | Fires duck and sway in the wind, and campfires light more of the ground around them. On fast computers the nearest fire casts shadows in the dark. | you | not measured | written |
| `soft_shadows` | On fast computers the shadows of sun and moon reach 1.5 times further, and close ones stay as sharp. | you | not measured | written |
| `ground_fog` | Mist in the morning, in the evening and after rain: in valleys, and between the trees, where the low sun draws light shafts. Nothing of it on a clear noon. | you | not measured | written |
| `storm_light` | The light changes when a storm comes, and with clouds on LOW the blue sky closes. | you | not measured | written |
| `color_grade` | Slight colour changes by time of day and weather, and shade you can see into, on top of whatever colour grade the player has. Nights are left as they are. | you | not measured | written |
| `clean_picture` | Film grain, dark corners and colour fringes are reduced; at night the corners stay dark. What the game's menu switches off stays off. | you | not measured | written |
| `texture_detail` | Sharper textures at a flat angle and at a distance, except on slow computers. | you | not measured | written |

## Small life

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `roof_drips` | Water drips from the edges of roofs in the rain and for a while after it. | you | not measured | written |
| `rain_splash` | Drops splash where rain hits the ground, logs and roofs. | you | not measured | written |
| `fire_embers` | Embers rise from a fire and drift with the wind. | you | not measured | written |
| `breath_cold` | Breath is visible in cold air, thicker the colder it is. | you | not measured | written |
| `dust_motes` | Dust floats in the light inside your buildings. | you | not measured | written |
| `leaf_fall` | Leaves fall from the trees. The game does it already: nearly every tree near the player drops leaves, in the colours of the season. | you | none | dropped |
| `fireflies` | Fireflies on warm nights. The game has them already, with light of their own, in 186 places. | you | none | dropped |
| `hit_dust` | A log, plank or stone set into a building raises a little dust. Tool hits already raise dust in the game. | you | not measured | written |
| `log_weight` | A falling log raises dust and chips, and a log or tree that lands near you is felt. | you | not measured | written |

## World

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `animals_shelter` | Fewer animals and birds come out while it rains hard; they come back when it clears up. | host | not measured | written |
| `no_clip_animals` | The walls of a base stop deer and other animals, as they already stop enemies. | host | not measured | written |
| `fair_respawn` | After a knockout above ground nobody wakes up next to a group of enemies: the game takes the next closest place, some 300 m on. | host | not measured | written |
| `distant_camps` | The burning fires of villages can be seen up to 500 m away (50 in the plain game), their smoke up to 1300 m (700). | you | not measured | written |
| `companion_unstuck` | A companion who has been stuck for 20 seconds gets onto free ground nearby as soon as no player can see it. | host | not measured | written |
| `warm_home` | A burning fire warms the whole closed room, not only the spot next to it. | you | not measured | written |
| `hot_food` | Cooked food and stews keep you warm for a few minutes. | you | not measured | written |
| `season_matters` | Seasons make more of a difference. | host | not measured | dropped: the game already changes temperature, berries, spawning, rain, snow and wind with the season; anything stronger would make it harder, which this mod does not do |

## Building

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `exact_dismantle` | Only the piece in the crosshair comes off, never one behind or beside it. When it is unclear which piece is meant, nothing comes off. | you | not measured | written |
| `dismantle_outline` | A thin line around the piece that would come off. It fills while the key is held and turns amber when something rests on the piece. | you | not measured | written |
| `build_reason` | A few words under the crosshair say why something cannot be placed, and a red line shows what is in the way. | you | not measured | written |
| `build_help` | Bushes, small stones and dropped things no longer block a building, and what barely does not fit moves up to 25 cm aside. Slopes, supports and forbidden zones keep their rules. Materials are not taken from nearby storage: a host without the mod could not carry that out. | you | not measured | written |

## Interface

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `settings_page` | All settings on a page inside the game's options, in English and Russian. | you | not measured | written |
| `menu_mark` | COMPLETE stands over the game's title in the main menu, with the mod's version beside it. There is no switch for it: it is there while the mod is on. | you | main menu only | written |
| `inventory_camera` | The inventory camera follows the cursor twice as quickly; the speed can be set. | you | not measured | written |
| `hud_fade` | The ring with health and needs fades while nothing in it changes, and is back at once when something does. | you | not measured | written |
| `hints` | Four short hints about things the game does not explain, each only once, never in a fight or a cutscene. | you | not measured | written |
| `damaged_structures` | Damaged pieces of a building have an outline while you hold the repair tool; red ones are close to breaking. Joining somebody else's game, you see the visibly bent ones. | you | only with the tool in hand | written |
| `storage_labels` | Storage shows what is in it. | you | none | dropped: the game shows the item and "3/10" itself, on every kind of storage but three |
| `subtitles` | Larger subtitles on a dark ground. | you | not measured | written |

## Speed

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `foliage` | On low quality trees become flat pictures closer to you, and bushes and grass reach less far. Can be fixed at a level from Less to Minimum. | you | not measured | written |
| `shadow_cache` | The far part of the shadow of the sun and the moon is drawn on every second frame. On low quality less often still, and small things far away cast none. | you | not measured | written |
| `sky_update` | The light and the reflections of the sky are computed five times a second. The game does it on every frame. | you | not measured | written |
| `light_culling` | Small lights far away, and their shadows, are left out. | you | not measured | written |
| `ripple_sim` | Ripples on the sea are computed in full only close to the sea. | you | not measured | written |
| `gc_smooth` | The game's memory clean-up takes smaller steps, so the frame rate dips less while it runs. | you | not measured | written |
| `low_vram` | When the graphics card's memory is nearly full, distant textures become coarser instead of the game stuttering. | you | not measured | written |
| `background_fps` | The game draws less while its window is in the background. Not while you host. | you | not measured | written |
| `ai_lod` | Characters far away think less often. The game does this already: it has a slower rhythm for far ones, and beyond that they exist only as data. | host | none | dropped |
| `load_smooth` | Loading while you walk causes fewer hitches. The game already gives textures 2 ms per frame and keeps their buffer; more would lengthen the hitch, less would show blurred textures for longer. | you | none | dropped |
| `physics_smooth` | Physics are spread more evenly over the frames. The game already allows three steps at most after a hitch and fits the length of a step to the frame rate. | you | none | dropped |

## Cinema mode

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `cinema` | A free camera with smooth flights between saved points, without the display and the hands, and a switch that shows the same place with and without the mod. Your character stays where it is. | you | not measured | written |
