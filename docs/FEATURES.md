# Features

Everything sotf-complete is meant to do, and how far it is. The names in `code` are the switches in `sotf-complete.ini`: each one is `on` or `off`, and those that belong to a [quality preset](../README.md#speed) say `preset`. [Этот список на русском](FEATURES.ru.md)

**In co-op** says who needs the mod:

- **you**: it changes only your own picture, sound, interface or speed. It works for whoever has the mod, and nobody else notices.
- **host**: it changes the shared world. It runs in single player and on the host, and the other players see the result without the mod.

**Cost** is time per frame on the processor, measured in the game; what a feature adds on the graphics card is part of the [measured frame rates](../README.md#speed). **Status** is one of these:

| Status | Meaning |
|---|---|
| planned | not written yet |
| written | written and checked against the game's files, not yet tried in the game |
| runs | runs in the game (build of 10 September 2026) without errors; nobody has looked at its effect closely yet |
| works | its effect has been seen, heard or measured in the game (same build) |
| dropped | not possible, or the game already does it well; the table says why |

## Sound

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `indoor_muffle` | Rain, wind, thunder, forest and running water are quieter and duller indoors, depending on how closed the room is: an open door or window lets them in again, a tent holds little back. | you | 0.03 ms | works |
| `roof_rain` | Rain drums on the roof above you, on wood, cloth or metal, louder the harder it rains and quieter with another floor above. | you | 0.04 ms | runs |
| `thunder_delay` | Thunder arrives after the lightning, three seconds for each kilometre and six at most. | you | under 0.01 ms | works |
| `wall_muffle` | Voices, steps, fires, traps and radios behind a wall, a closed door or a hill are duller than in the open. A tree does not count. | you | 0.03 ms | runs |
| `room_echo` | Your steps, tools and shots have a short echo in a house, longer in a larger room. Caves and bunkers keep the echo the game gives them; tents and open land have none. | you | under 0.01 ms | runs |
| `storm_house` | In a strong wind a wooden house creaks now and then and a tent flaps. | you | under 0.01 ms | runs |
| `wildlife_hush` | Birds, frogs and insects fall silent in rain and when a cannibal or creature is near, and come back little by little. The game itself already changes them between day and night. | you | under 0.01 ms | runs |
| `cooking_cues` | Meat and fish on a fire sizzle louder as they cook, and you hear when they are done, about to burn and burnt. As a guest you hear what the game plays: only the host knows the times. | you | under 0.01 ms | runs |
| `inventory_world_sound` | The world stays audible while the inventory is open. | you | none | dropped: the game already does it. Opening the inventory changes no volume, snapshot or time, and the listener stays with the player. |
| `valley_echo` | Shots, explosions, falling trees and the axe come back as an echo from the hills and cliffs that are really around you: strong in open country, not at all in a dense forest, indoors or in a cave. | you | under 0.01 ms | works |
| `far_sounds` | A far shot, explosion or falling tree is heard after you see it, one second for every 340 metres, and duller the farther it is. Explosions carry up to 400 metres. | you | under 0.01 ms | runs |
| `stunned_ears` | After an explosion nearby everything sounds dull for a few seconds, after a shot in a closed room or a cave for about one. Ringing in the ears is an option, off by default. | you | under 0.01 ms | works |
| `heartbeat` | You hear your heart when your health is below 35 %, faster and louder the less is left, and softly when you are out of breath. | you | under 0.01 ms | works |
| `hit_weight` | Hits on flesh and blocked blows get a deep thump under their sound; a blow that lands on you is deeper, the harder it was. | you | under 0.01 ms | works |
| `distant_calls` | A loon from the side of a real lake at night, a woodpecker by day, crows in autumn and winter: seldom, and never while the forest holds its breath. | you | under 0.01 ms | works |

## Light and picture

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `cave_eyes` | Eyes adapt in caves within seconds: what is close can be made out without a lamp, and caves stay dark. Off by default: caves are meant to be dark. | you | not measured | written |
| `night_mood` | Moonlit nights in which trees, water and the ground around you can be made out; darker without a moon or in a storm. Off by default: the nights of the game are dark, and they stay so. | you | under 0.01 ms | works |
| `better_lighter` | Lighter, torch and flashlight reach further and end softly; the violet arc of the lighter can burn like fire instead. | you | under 0.01 ms | works |
| `living_fire` | Fires duck and sway in the wind, and campfires light more of the ground around them. From the `high` preset up the nearest fire casts shadows in the dark. | you | 0.02 ms | works |
| `soft_shadows` | The shadows of sun and moon reach 1.5 times further with the `high` preset and twice as far with `ultra`, and close ones stay as sharp. | you | under 0.01 ms | works |
| `ground_fog` | A layer of mist that lies on the bottom of the valley at dawn, thins out in the sun and comes back in the evening and after rain. The low sun draws light shafts through it. Hardly any at noon and at the coast, none at night. | you | under 0.01 ms | works |
| `starry_sky` | A clear night shows the Milky Way and thousands of stars. The ground stays as dark as it is. | you | under 0.01 ms | works |
| `storm_light` | The light changes when a storm comes: heavy clouds, colder colours, and heavy rain that hides the far shore and the end of the forest. With clouds on LOW the blue sky closes. | you | under 0.01 ms | works |
| `color_grade` | Slight colour changes by time of day and weather, and shade you can see into, on top of whatever colour grade the player has. Nights are left as they are. | you | under 0.01 ms | works |
| `clean_picture` | Film grain, dark corners and colour fringes are reduced; at night the corners stay dark. What the game's menu switches off stays off. A broken pixel can no longer spread until the screen is black. | you | under 0.01 ms | works |
| `texture_detail` | Sharper textures at a flat angle and at a distance: 4-fold filtering with the `medium` preset, 8-fold with `high`, 16-fold with `ultra`. | you | 0.01 ms | runs |
| `light_bounce` | A fire lights the trunks and the ground around it, a room with a lamp is bright up to the ceiling, and flashlight and sun light up what is around the place they shine on. A night without a lamp stays as dark as it is. From the `high` preset up. | you | 0.01 ms | works |
| `lamp_shadows` | The nearest lamp you have built casts shadows in the dark, two with `ultra`, and grass, stones and tools get small shadows in the light of fires, lamps, lighter and torch. From the `high` preset up. | you | under 0.01 ms | works |
| `deep_corners` | By day it gets darker between roots, under bushes and in the corners of rooms, and every stone and blade of grass has its shadow. Needs ambient occlusion above LOW in the graphics menu. From the `high` preset up. | you | under 0.01 ms | works |
| `cloud_shadows` | On a bright day there are more clouds, and their shadows wander over forest and mountains. For the clouds setting LOW; on HIGH the game has that. | you | under 0.01 ms | works |
| `clear_water` | You can see the bottom of lakes and streams down to 2 or 3 metres, with a net of sunlight moving on it. With `ultra` also when the water quality is LOW. | you | under 0.01 ms | works |
| `wet_rock` | The rock of the caves is damp and shines in the light of your lamp, not only while it rains above. | you | not measured | written |

## Small life

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `roof_drips` | Water drips from the edges of roofs in the rain and for a while after it. | you | under 0.01 ms | works |
| `rain_splash` | Drops splash where rain hits the ground, logs and roofs. | you | 0.03 ms | runs |
| `fire_embers` | Embers rise from a fire and drift with the wind. | you | under 0.01 ms | works |
| `breath_cold` | Breath is visible in cold air, thicker the colder it is. | you | under 0.01 ms | works |
| `long_tracks` | Footprints in snow and soft ground last several times as long. | you | not measured | written |
| `dust_motes` | Dust floats in the light inside your buildings. | you | under 0.01 ms | runs |
| `leaf_fall` | Leaves fall from the trees. The game does it already: nearly every tree near the player drops leaves, in the colours of the season. | you | none | dropped |
| `fireflies` | Fireflies on warm nights. The game has them already, with light of their own, in 186 places. | you | none | dropped |
| `hit_dust` | A log, plank or stone set into a building raises a little dust. Tool hits already raise dust in the game. | you | under 0.01 ms | runs |
| `log_weight` | A falling log raises dust and chips, and a log or tree that lands near you is felt. | you | 0.07 ms | runs |
| `thick_snow` | Many more snowflakes, more the harder it snows, driven by the wind. They end on roofs and on the ground. From the `medium` preset up. | you | 0.05 ms | works |
| `puddles` | Rain leaves puddles on flat ground under the open sky. They mirror what is around them and dry up afterwards. | you | under 0.01 ms | works |
| `rainbow` | A rainbow with a faint second one opposite a low sun, in light rain and for some minutes after it. Replaces the game's own, which is smaller and gone in a minute and a half. | you | under 0.01 ms | works |
| `shooting_stars` | In a clear night a shooting star crosses the sky every minute or two, now and then a bright one. | you | under 0.01 ms | works |
| `moonrise` | The moon is orange low over the horizon, and in some nights a faint ring surrounds it. The ground stays as dark as it is. | you | under 0.01 ms | works |
| `northern_lights` | In some clear winter nights green and violet curtains of light rise high in the north, rarely also in spring and autumn. | you | under 0.01 ms | works |
| `rain_steam` | When the sun comes out after the rain, thin steam rises from wet ground; a thin veil, for a few minutes. | you | under 0.01 ms | works |
| `season_air` | Pollen and seeds in the spring and summer sun, leaves that come down all autumn and are driven on by gusts, snow blown along it by strong winter wind. | you | under 0.01 ms | works |
| `fire_smoke` | A tall column of smoke over the campfires you have built. Thin beside the fire, it leans with the wind and can be seen from 300 m away. | you | under 0.01 ms | works |
| `moths` | In mild, dry nights moths circle around lamps and fires near you. | you | under 0.01 ms | runs |
| `gun_smoke` | Smoke hangs in front of a gun for a moment after a shot and drifts with the wind; after several shots it curls from the barrel. | you | under 0.01 ms | works |
| `sky_birds` | Flocks cross the sky, most of them in the morning and evening; geese in a V in autumn, some in spring; around noon a bird of prey circles over a hill. | you | 0.03 ms | works |
| `startled_crows` | A shot, an explosion or a falling tree sends up the crows in the trees near by. They circle, caw and leave; those trees then stay empty for five minutes. | you | under 0.01 ms | works |
| `dusk_bats` | At sunset and at sunrise bats hunt over clearings; once an evening a stream of them leaves a cave near you. None in rain or winter. | you | under 0.01 ms | works |
| `fish_jump` | Now and then a fish leaps out of a calm lake, with a splash and rings on the water. | you | under 0.01 ms | works |
| `butterflies` | On dry, sunny days butterflies flutter over meadows, rest on stones and logs, and give way to you. | you | 0.03 ms | works |
| `dragonflies` | On warm, dry days dragonflies hover and dart over lakes and rivers. | you | 0.03 ms | works |
| `cave_drips` | Drops fall from the ceiling of the caves around you and splash; now and then you hear one land, with an echo. | you | not measured | written |
| `cave_mist` | Thin mist lies on the floor of the caves and shows in the light of a lamp; in the dark there is nothing to see of it. | you | not measured | written |

## World

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `animals_shelter` | Fewer animals and birds come out while it rains hard; they come back when it clears up. | host | under 0.01 ms | runs |
| `no_clip_animals` | The walls of a base stop deer and other animals, as they already stop enemies. | host | under 0.01 ms | runs |
| `fair_respawn` | After a knockout above ground nobody wakes up next to a group of enemies: the game takes the next closest place, some 300 m on. | host | 0.02 ms | runs |
| `distant_camps` | By night the burning fires of villages can be seen as points of light up to 1000 m away; their flames up to 500 m (50 in the plain game), their smoke up to 1300 m (700). | you | under 0.01 ms | works |
| `companion_unstuck` | A companion who has been stuck for 20 seconds gets onto free ground nearby as soon as no player can see it. | host | under 0.01 ms | runs |
| `warm_home` | A burning fire warms the whole closed room, not only the spot next to it. | you | under 0.01 ms | runs |
| `hot_food` | Cooked food and stews keep you warm for a few minutes. | you | under 0.01 ms | runs |
| `handful` | Take one stick, stone or arrow, and the others of its kind that lie beside it follow. | you | under 0.01 ms | works |
| `season_matters` | Seasons make more of a difference. | host | not measured | dropped: the game already changes temperature, berries, spawning, rain, snow and wind with the season; anything stronger would make it harder, which this mod does not do |

## Building

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `exact_dismantle` | Only the piece in the crosshair comes off, never one behind or beside it. When it is unclear which piece is meant, nothing comes off. | you | under 0.01 ms | works |
| `dismantle_outline` | A thin line around the piece that would come off. It fills while the key is held and turns amber when something rests on the piece. | you | under 0.01 ms | works |
| `build_reason` | A few words under the crosshair say why something cannot be placed, and a red line shows what is in the way. | you | under 0.01 ms | works |
| `build_help` | Bushes, small stones and dropped things no longer block a building, and what barely does not fit moves up to 25 cm aside. Slopes, supports and forbidden zones keep their rules. Materials are not taken from nearby storage: a host without the mod could not carry that out. | you | under 0.01 ms | works |
| `hold_store` | Hold the key that puts one thing into a holder, and all you have of its kind goes in. Hold the key that takes one out, and they come to you until your bag is full. Never more goes in than you have. Logs and stones still go one by one. | you | under 0.01 ms | works |
| `storage_look` | What is in a rack or on a shelf can be read from up to 7 m away: "Stick 14 of 40". | you | under 0.01 ms | works |
| `last_plan` | The key K brings back the plan you last took from the book, turned the way you had turned it. | you | under 0.01 ms | works |
| `fine_turn` | A tap turns a plan by a degree or two. Held, the turning gathers speed and ends up faster than in the plain game. | you | under 0.01 ms | works |
| `plan_needs` | At a building you have started, a line says what you still have to get beyond what you carry, and how much of it is nearby: "Still to get: Log 12 (7 nearby)". Silent when nothing is missing. | you | under 0.01 ms | works |
| `repair_info` | With the repair tool in hand you see how strong a piece is and how many blows it needs, or how many pieces nearby are damaged. A guest is told only how many are visibly bent. | you | under 0.01 ms | works |
| `home_fires` | When you come home, a line in the corner says whether a fire you left burning is out, burned down completely or will not last long. A guest is told only that it is out. | you | under 0.01 ms | works |
| `home_news` | When you come home, one line in the corner says what happened while you were away: traps that have gone off or caught an animal, ripe plants, damaged pieces of buildings. A guest is not told about damage. | you | not measured | written |
| `open_gate` | Walk away from a palisade gate you left open, and a line in the corner says so, once. | you | under 0.01 ms | works |

## Interface

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `settings_page` | All settings on a page inside the game's options, in English and Russian. | you | 0.03 ms | works |
| `menu_mark` | COMPLETE stands over the game's title in the main menu, with the mod's version beside it. There is no switch for it: it is there while the mod is on. | you | main menu only | works |
| `inventory_camera` | The inventory camera follows the cursor twice as quickly; the speed can be set. | you | under 0.01 ms | runs |
| `hud_fade` | The ring with health and needs fades while nothing in it changes, and is back at once when something does. | you | under 0.01 ms | works |
| `hints` | Four short hints about things the game does not explain, each only once, never in a fight or a cutscene. | you | under 0.01 ms | runs |
| `damaged_structures` | Damaged pieces of a building have an outline while you hold the repair tool; red ones are close to breaking. Joining somebody else's game, you see the visibly bent ones. | you | only with the tool in hand | runs |
| `storage_labels` | Storage shows what is in it. | you | none | dropped: the game shows the item and "3/10" itself, on every kind of storage but three |
| `subtitles` | Larger subtitles on a dark ground. | you | under 0.01 ms | runs |
| `zoom` | Hold F and the view comes twice as close, smoothly, with the mouse slower to match. It gives way to aiming, the binoculars and cutscenes. | you | under 0.01 ms | works |
| `auto_run` | H lets you run on by yourself while you steer with the mouse. The key again, forward or back, a menu, a seat, a wall, deep water or a deep drop ends it. Out of breath you walk until you have recovered. | you | under 0.01 ms | works |
| `pickup_count` | The game's line after a pick-up also says how many you carry and how many fit: 14/20. | you | under 0.01 ms | runs |
| `spent_arrows` | With a bow or a crossbow in your hands, its arrows that lie around or stick in something nearby have a thin outline. | you | not measured | written |
| `look_info` | Look at a fire, food on it, a drying rack or a growing plant, and a few words under the crosshair say how far it is. As a guest you see fires and plants only. | you | under 0.01 ms | works |
| `way_mark` | N marks the place where you stand on the map of the GPS, and takes the mark away again. Up to 12 in each world, kept in the mod's folder and not in the save. | you | under 0.01 ms | works |
| `inventory_clock` | The day and the time stand above the open inventory. | you | under 0.01 ms | works |
| `save_reminder` | A line in the corner when you have not saved for 30 minutes, in a quiet moment. | you | under 0.01 ms | works |

## Playing together

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `friend_down` | When a friend is lying on the ground, a line in the corner says so, how far away and in which direction, until somebody has helped them up. | you | not measured | written |
| `friend_distance` | From 25 m on, the distance stands below the name the game hangs over a friend. | you | not measured | written |
| `sleep_news` | Who waits in bed is told who is still up and where they are; who is up is told that somebody waits in bed. | you | not measured | written |

## Speed

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `foliage` | Trees become flat pictures closer to you, and bushes and grass reach less far. On with the `low` preset; its level goes from `less` to `minimum`. | you | under 0.01 ms | works |
| `shadow_cache` | The far part of the shadow of the sun and the moon is drawn on every second frame. With the `low` preset less often still, and small things far away cast none. | you | under 0.01 ms | works |
| `sky_update` | The light and the reflections of the sky are computed five times a second. The game does it on every frame. | you | under 0.01 ms | works |
| `light_culling` | Small lights far away, and their shadows, are left out. | you | under 0.01 ms | runs |
| `ripple_sim` | Ripples on the sea are computed in full only close to the sea. | you | under 0.01 ms | runs |
| `gc_smooth` | The game's memory clean-up takes smaller steps, so the frame rate dips less while it runs. | you | under 0.01 ms | works |
| `low_vram` | When the graphics card's memory is nearly full, distant textures become coarser instead of the game stuttering. | you | under 0.01 ms | runs |
| `background_fps` | The game draws less while its window is in the background. Not while you host. | you | under 0.01 ms | runs |
| `ai_lod` | Characters far away think less often. The game does this already: it has a slower rhythm for far ones, and beyond that they exist only as data. | host | none | dropped |
| `load_smooth` | Loading while you walk causes fewer hitches. The game already gives textures 2 ms per frame and keeps their buffer; more would lengthen the hitch, less would show blurred textures for longer. | you | none | dropped |
| `physics_smooth` | Physics are spread more evenly over the frames. The game already allows three steps at most after a hitch and fits the length of a step to the frame rate. | you | none | dropped |
| `fast_loading` | While a world loads, the game spends nearly all its time on that. Measured on a hard disk: 53 s instead of 66. | you | under 0.01 ms | works |
| `read_ahead` | On a hard disk, what a world needs is read while you are in the menu, from the second world on. Together with `fast_loading`: 44 s instead of 66 with nothing of the game in the computer's memory yet, 63 instead of 67 with much of it there. Rests while `fast_loading` is off. | you | under 0.01 ms | works |
| `quick_start` | The logo before the menu stays 1.5 s instead of 5. | you | under 0.01 ms | works |
| `far_plants` | Bushes, plants and stones fade in from further away: 1.4 times with `high`, 1.8 with `ultra`. | you | under 0.01 ms | runs |

## Cinema mode

| Feature | What it does | In co-op | Cost | Status |
|---|---|---|---|---|
| `cinema` | A free camera with smooth flights between saved points, without the display and the hands, and a switch that shows the same place with and without the mod. Your character stays where it is. | you | under 0.01 ms | works |
