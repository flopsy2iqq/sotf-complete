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
| `cave_eyes` | Eyes adapt in caves: neither pitch black nor grey. | you | not measured | planned |
| `night_mood` | Nights are dark and still readable. | you | not measured | planned |
| `better_lighter` | Lighter, torch and flashlight reach further and fade more softly. | you | not measured | planned |
| `living_fire` | Fires flicker with the wind and give warmer light. | you | not measured | planned |
| `soft_shadows` | Shadow distance and softness follow the quality setting. | you | not measured | planned |
| `ground_fog` | Fog lies in valleys, in the morning and after rain. | you | not measured | planned |
| `storm_light` | The light changes when a storm comes. | you | not measured | planned |
| `color_grade` | Slight colour changes by time of day and weather. | you | not measured | planned |
| `clean_picture` | Film grain, dark corners and colour fringes can be reduced. | you | not measured | planned |
| `texture_detail` | Sharper textures at a distance, as far as the video memory allows. | you | not measured | planned |

## Small life

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `roof_drips` | Water drips from the edge of a roof. | you | not measured | planned |
| `rain_splash` | Drops splash where rain hits the ground. | you | not measured | planned |
| `fire_embers` | Embers rise from a fire. | you | not measured | planned |
| `breath_cold` | Breath is visible in the cold. | you | not measured | planned |
| `dust_motes` | Dust floats in rays of light. | you | not measured | planned |
| `leaf_fall` | Leaves fall from the trees. | you | not measured | planned |
| `fireflies` | Fireflies on warm nights. | you | not measured | planned |
| `hit_dust` | Dust and chips where a tool hits. | you | not measured | planned |
| `log_weight` | A falling log or tree raises dust and is felt. | you | not measured | planned |

## World

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `animals_shelter` | Animals look for shelter in bad weather. | host | not measured | planned |
| `no_clip_animals` | Animals no longer run through walls. | host | not measured | planned |
| `fair_respawn` | Nothing appears right next to you or inside your base. | host | not measured | planned |
| `distant_camps` | Fires and smoke of villages can be seen from afar. | host | not measured | planned |
| `companion_unstuck` | A companion who is stuck gets free again. | host | not measured | planned |
| `warm_home` | A fire warms the closed room around it. | host | not measured | planned |
| `hot_food` | Hot food warms you. | host | not measured | planned |
| `season_matters` | Seasons make more of a difference. | host | not measured | planned |

## Interface

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| settings page | All settings on a page inside the game, in English and Russian. | you | not measured | planned |
| `inventory_camera` | The inventory camera moves faster. | you | not measured | planned |
| `hud_fade` | The display fades out when nothing in it changes. | you | not measured | planned |
| `hints` | Short hints about things the game does not explain. | you | not measured | planned |
| `damaged_structures` | Damaged parts of a building stand out while you hold the repair tool. | you | not measured | planned |
| `storage_labels` | Storage shows what is in it. | you | not measured | planned |
| readable subtitles | Subtitles that can be read on any background. | you | not measured | planned |

## Speed

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `foliage` | Grass and bushes take less time to draw. | you | not measured | planned |
| `shadow_cache` | Far shadows are drawn less often. | you | not measured | planned |
| `light_culling` | Small lights far away, and their shadows, are left out. | you | not measured | planned |
| `ai_lod` | Characters far away think less often. Off for players who join somebody else's game. | host | not measured | planned |
| `gc_smooth` | The game's memory clean-up is spread over many frames. | you | not measured | planned |
| `load_smooth` | Loading while you walk causes fewer hitches. | you | not measured | planned |
| `physics_smooth` | Physics are spread more evenly over the frames. | you | not measured | planned |
| `background_fps` | The game draws less while its window is in the background. | you | not measured | planned |
| `low_vram` | Settings for graphics cards with little video memory. | you | not measured | planned |

## Cinema mode

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `cinema` | A free camera with smooth flights between saved points, without the display and the hands, and a switch that shows the same place with and without the mod. Your character stays where it is. | you | not measured | planned |
