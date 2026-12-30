# Options: settings and files on the card

Everything is set on the card, in `Mods/ClusterIntegration/` next to the folder `Update`. Change something, insert the card again, and the installer applies the difference.

"Since" says in which release something first works.

## `settings.txt`: one file for everything (since beta 5)

Copy `settings.example.txt` to `settings.txt`, remove the `#` in front of a line, set the value. The example file explains every value. One `key=value` per line, `#` starts a comment.

- A line in `settings.txt` decides. For anything it does not name, the mod uses its default, or what one of the single files below says. A card set up for an earlier version keeps working.
- On Audi software P2711 and P2873 the turn box, the head-up display arrow and the flag are on by default since beta 5, with the box only in the cockpit tabs that do not show the phone's map. The installer's log says what is in effect (`settings: in effect: ...`).
- An update does not overwrite your `settings.txt`.
- The installer's log lists what it read and names every line it could not use.

### What is shown

| Key | Values | What it does |
|---|---|---|
| `carplay_map` | `1` on, `0` off | CarPlay map in the cockpit (the iPhone's instrument-cluster video). On in the package, through the file `enable_carplay_altscreen.txt`. A card with neither this line nor that file takes an installed map out, with CarPlay's turn hints and recent calls; the installer says so in a `NOTE:` at the end of its log. |
| `turn_box` | `1` on, `0` off | P2711 and P2873, on by default there: the phone's next turn in Audi's own cockpit box. Installs a hook in the navigation process. On the Asian software (`MH2p_AS_AUG35_P2873` and `MH2p_AS_AUG35_P2711`, ALPINE's navigation) a hook of its own, wireless CarPlay only; the head-up display arrow is not done there yet. |
| `turn_box_on_map` | `0` (default), `1` | With `turn_box`: `0` = the box makes way while the cockpit shows the phone's map (CarPlay or Android Auto) and is there in the other tabs, `1` = the box in every tab. The cockpit menu's choice **Route Info on Map** (where the submenu is off, the row **Turn Box on Map**) switches the same thing while driving and wins once it was used (it then also asks CarPlay to leave its turn card and arrival line out). |
| `hud_navigation` | `0`, `1`, `2` | The phone's next turn on the head-up display. On P2711 and P2873 with arrow and distance (same hook as the box) and `1` by default; elsewhere off by default, and `1` gives the street name only. `2` also hands on the other roads of the junction, which Audi draws as short stubs around the arrow (untested on a car). |
| `destination_flag` | `1` on, `0` off | With `turn_box` or `hud_navigation` on P2711 and P2873, on by default there: Audi's picture with the flag for the last 200 m. |
| `turn_animation` | `1` where `turn_box` or `hud_navigation` is on by default (Audi P2711 and P2873 with Audi's navigation), `0`, metres | The phone's next turn as an animation (junction, filling arrow, "in 150 m") in Audi's box and on the head-up display, from 300 m before the turn (`1`) or from the given distance (20 to 5000). That is the least distance: at speed it starts about 22 s before the turn (100 km/h: 610 m, at most 1500 m), before exits and forks from 96 km/h on at 2.1 km, and a turn once shown stays. The cockpit menu can set another least distance. Otherwise they show Audi's own picture. `0` turns it off. Audi with its navigation only. |
| `carplay_turns` | `1`, `0` | CarPlay's turn data for the box and the head-up display. Comes by itself with `turn_box` or `hud_navigation`; the key only overrules that. |
| `carplay_phone` | `1` on, `0` off | P2711 and P2873 with the Audi JAR, on by default there: CarPlay calls in the cockpit's phone tab (the call with its name; answer, hang up and mute there and with the steering-wheel key), the cockpit's call popup with "mute ringtone", and the iPhone's signal and provider instead of Audi's note. Installs `ClusterIntegration_Phone.jar`; without it Audi's phone classes run unchanged. With `carplay_map` also `carplay_phone.so` in `dio_manager`: the iPhone's recents in the cockpit's call list (choosing one calls it through CarPlay) and mute for wireless CarPlay (iAP2 `MuteStatusUpdate`). Over SSH: `carplay_phone_off` next to the daemon keeps `carplay_phone.so` passive, `carplay_phone_nomute` turns off its mute only, `/tmp/carplay_popup_off` keeps the call popup away until the next restart. |
| `carplay_multitouch` | `1` on, `0` off | Two fingers for CarPlay on the MMI screen: zoom, rotate and tilt in the map apps (CarPlay knows these gestures from iOS 26). On by default on P2711 and P2873 with `carplay_map`; elsewhere on Audi `1` asks for it. Installs `multitouch.so` in `dio_manager`, which tells the iPhone a touch screen with two fingers (Audi's own setting is one). `0` removes it and Audi's single finger is back. Over SSH: `multitouch_off` next to the daemon keeps it out, `/tmp/multitouch_off` until the unit restarts; `multitouch-sessions.log` in the ModKit log folder (it reaches the card) says per connection what the iPhone was told, when two fingers were down for the first time and the counts at the end; `/tmp/multitouch.log` has the changes of the number of fingers. No row in the cockpit menu. |
| `carplay_wired` | `1` on, `0` off, `2` measure | P2711 and P2873 with `carplay_map` only, on by default there. Driven with on an A6 C8 on P2711 and on a P2873 car with a head-up display. Wired CarPlay with what wireless has: turns in Audi's box, on the head-up display and as animation, recents, favourites, mute, EV routing. Installs `carplay_wired.so` in `dio_manager`, which reads wired CarPlay's iAP2 (it runs through the Cinemo SDK there, where the other hooks see nothing). `1` hands the messages to the turn, phone and EV hooks (marker `cluster/carplay_wired_active`, which alone switches over SSH); `2` is for tests and only reads along and logs. If CarPlay does not start by cable, try `0`. Logs: `/tmp/carplay_wired.log`, and `carplay-wired.log` in the ModKit log folder (it reaches the card): which path carried iAP2, the Identify by numbers, the phone's answer. Over SSH: `carplay_wired_off` next to the daemon keeps it out, `/tmp/carplay_wired_off` until the unit restarts. Details in `docs/audi-notes.md`. |
| `cockpit_size` | `1920x722`, `auto` | A fixed size for cars where the picture ends too early. On an Audi Q3 (software `MH2p_…_AU_P…`) the installer sets `1920x722` by itself; `auto` leaves the size to the daemon there too. |
| `daemon_log` | `1` on, `0` off | The cluster daemon writes a detailed log (`cluster_daemon.log`). |
| `carplay_phone_log` | `1` on, `0` off (default) | With `carplay_phone`: the phone's detailed logs, `carplay-phone.log` in the ModKit log folder and `/tmp/carplay_phone.log`. `diag.txt` turns them on as well. Marker `cluster/carplay_phone_log`. |
| `turn_animation_rename` | `1` (default), `0` | For special cases, with `turn_animation` (only when asked for it in an issue): the navigation hook gives Audi's own box and head-up display windows the names `A20` and `A60`, which the display manager does not take, so the animation's windows stay in place. `0` leaves Audi's names; the animation then takes its place back whenever Audi's window returns. Marker `cluster/komo_rename`. |
| `carplay_park_sensors` | `1` on, `0` off | P2711 and P2873 with the Audi JAR, on by default there: CarPlay stays on the MMI beside Audi's parking-sensor popup instead of making way for Audi's menu. Camera, park assist and manoeuvre assist take the screen as before; after switching from the camera to the sensors, CarPlay comes back after 2 s. When the camera closes, the MMI shows CarPlay again instead of Audi's main menu. Installs `ClusterIntegration_ParkSensors.jar`; `0` removes it and Audi's rule applies. |
| `park_auto_camera` | `1` on, `0` off (default) | Option, needs `carplay_park_sensors`: when the parking sensors come on by themselves while driving slowly, Audi's camera button in the popup is pressed once for you (the parking control unit decides). |
| `park_reverse_view` | `1` on, `0` off (default) | Option, needs `carplay_park_sensors`: when reverse gear is engaged while the camera shows the front view (in the parking box or crossing mode), Audi's rear view button of the camera view is pressed once for you (the parking control unit decides). Switching back to the front view in reverse gear stays. When reverse gear goes out (also to N or P) while the camera runs and shows the rear view, the front view button is pressed once in the same way. On anyway while `park_auto_camera` is on (also when switched on in the cockpit menu). Marker `cluster/park_reverse_view`; without either switch the log says what it would have done. |
| `aa_view_insets` | `1` on (default), `0` off | Android Auto: the cockpit map follows the cockpit view. Known issue: on an OPPO Find X9 Ultra (Android Auto 18.3) this froze Android Auto on both screens after a few view changes, right after the new margins went out; a Pixel 7 and a Samsung S25 never froze, and the OPPO did not freeze with `0`. With `0` the map keeps the margins of the connection, as up to beta 6; the arrival time (`aa_arrival`) and Audi Only hiding Google's turn card (decided when the phone connects) work without it. `aa_nav.so` in `gal` sends the phone new margins (UpdateUiConfigRequest) when the view changes: in every view the area CarPlay uses there (`map_area_*` below), as margins of the 1920x1080 stream; with another stream size the views keep the margins of the connection. In the large Performance view without Audi's box over the map (the cockpit menu's "Phone Only", or no box) it is the area of `map_area_sport_wide`. Optional `cluster/aa_nav.conf` with `large=`, `small=`, `sport_large=`, `sport_small=`, `sport_wide=` (top,bottom,left,right in stream pixels). `0` writes the marker `cluster/aa_insets_off`. |
| `aa_arrival` | `1` on (default), `0` off | Android Auto's arrival time in Audi's box. `aa_nav.so` asks the phone as protocol 4.3 (the receiver asks as 1.3; 4.3 also lets **Audi Only** in the cockpit menu take Google's turn card off the cockpit map), takes its modern navigation messages and translates them for the receiver; the arrival goes to `/tmp/aa_eta`, which the box shows. Marker `cluster/aa_arrival`. |
| `aa_arrival_line` | `1` (default), `0` | Android Auto with **Audi Only** in the cockpit menu: `1` gives every view the area's own top and bottom, Google's arrival line stays at the bottom of the map. `0` pushes the line below the cockpit (insets top 100, bottom 120 in every view); with a route Google then puts the car at the lower edge of the cockpit (A6 C8, P2711, Performance, 2026-12-15). Marker `cluster/aa_arrival_line_off` for `0`. |
| `cockpit_menu` | `1` on (default), `0` off | The **Smartphone Cockpit** submenu of the cockpit's navigation menu, see below. `0`: no submenu, and what its rows stored does not count. Marker `cluster/cockpit_menu_off`. |
| `ev_routing` | `1` on, `0` off (default) | Trial, read by `Mods/EvRoute` (a separate mod in the package), not by the installer of ClusterIntegration, whose log lists the line as ignored. Apple Maps gets the car as an electric vehicle over CarPlay, with live state of charge and range, for the battery on arrival and charging stops. Developed by andy83-projects on an e-tron 55 (US, `MH2p_US_AUG35_P2873`); the values in `Mods/EvRoute/Update/evroute.conf` are that car's, the charging curve is still a placeholder. `0` or no line removes its files at the next insert. Details: [src/evroute/README.md](../src/evroute/README.md). |

The hook in the navigation process is written for the two builds of the navigation program it knows (P2711, P2873). On any other build the installer says so and changes nothing there.

### The Smartphone Cockpit menu in the car

On P2711 and P2873 the cockpit's navigation menu has a row **Smartphone Cockpit** as its second, below Audi's map row, also without a phone. Everything the mod can switch in the car is in the list it opens; the two checkboxes Beta 6 had in the navigation menu itself (Smartphone Map, Turn Box on Map) are there only where the submenu is off. The list has these rows, as far as each is installed:

| Row | Same as | Takes effect |
|---|---|---|
| Smartphone Map (checkbox) | the row of that name in the navigation menu | at once |
| **Route Info on Map**, one of four: **Phone Only** / **Phone and Audi** / **Audi Only** / **Audi Hint Off Everywhere** | Who shows the turn. `turn_box` and `turn_box_on_map`: Phone Only = the box in the other cockpit tabs, the phone's turn card on its map (the default); Phone and Audi = the box over the phone's map and CarPlay's turn card as well, at the top in the middle (the car keeps this one in `cockpit_menu.txt` as `turn_box_and_card`, there is no line for it in `settings.txt`); Audi Only = the box also over the phone's map, and CarPlay leaves its turn card and arrival line out; Audi Hint Off Everywhere = no box in any tab, the phone draws its own turn card on its map. Where the submenu is off, the checkbox **Turn Box on Map** in the navigation menu shows the same setting; checking it switches the box on as well | at once |
| Destination Flag (checkbox, like the rows below) | `destination_flag` | at the next arrival |
| Turn Animation | `turn_animation` (on = from the distance installed) | at once |
| **Turn Animation From**, one of four: 300 m / 500 m / 800 m / 1000 m | the least distance of `turn_animation`; no row is chosen while `settings.txt` has another distance. Kept in `cockpit_menu.txt` as `turn_animation_dist` | at once |
| Auto Park Camera | `park_auto_camera` (and with it the rear view in reverse gear, `park_reverse_view`); the row is there with `carplay_park_sensors`, and can also switch it on | at the next time the sensors come by themselves or reverse gear is engaged |

How it goes together with `settings.txt`:

- `settings.txt` and its defaults decide what is installed. The menu switches what is installed off and on again while the car runs; hooks and jars stay where they are. Something that is not installed has no row. To take the hook out of Audi's navigation again, use `settings.txt`.
- Once a row was used, it counts instead of the line in `settings.txt`, until it is switched back in the menu. The installer's log names them: `cockpit menu: switched in the car: turn_box=0 ...`.
- The car keeps the choices in `/mnt/ota/modkit/cockpit_menu.txt` (`key=0` or `key=1` per line; Smartphone Map and Turn Box on Map keep their own files `carplay_map.txt` and `turn_box_on_map.txt`). They survive restarts and updates; the uninstaller removes them.
- `cockpit_menu=0` takes the submenu away and makes the car ignore `cockpit_menu.txt`. Over SSH the file `/mnt/ota/modkit/menu_off` does the same. Both take effect at the next start of the MMI.
- The rows apply to CarPlay and to Android Auto. One difference: with **Audi Only** CarPlay leaves its own turn card and arrival line out. Android Auto takes Google's turn card off the cockpit map through `aa_arrival` (on by default, see above; seen on an A6 C8 with one phone); since `aanav11` that is decided when the phone connects, so a change of this row while Android Auto runs moves the map at once but takes the turn card on or off from the next connection. `aa_arrival_line` (see above) decides about Google's arrival line. With `aa_arrival=0` Audi's box comes over the phone's map and Google's turn card stays, so **Audi Only** and **Phone and Audi** look the same there. **Auto Park Camera** belongs to `carplay_park_sensors`, so to CarPlay.
- On a unit of an Asian region (Japan, China, Korea, Taiwan) the submenu is there as well since `issue23-10`, in place of Audi's auto zoom submenu, which those units do not show (they have an auto zoom checkbox instead); Audi's menu of warnings stays. Tried in an A6 C8 on MH2p_AS_AUG35_P2873.
- The rows of the mod in the cockpit menu come in the MMI's language where the mod has it: English, German and Chinese so far, English for every other language. In German they read Smartphone-Karte, Routeninfos auf Karte (Nur Handy / Handy und Audi / Nur Audi / Audi-Hinweis überall aus), Zielflagge, Abbiege-Animation and Parkkamera auto (and Hinweis auf Karte for the checkbox in the navigation menu where the submenu is off). The texts are short on purpose: in the cockpit view with the large gauges a row shows about 19 characters and cuts the rest (the menu's own name is cut there; the four choices for the turn hints fit since `menue11`). After a change of the MMI's language the menu follows the next time it opens. Logs always use the English names.

### The CarPlay map

The iPhone reads these when it connects, so after the card ran, reconnecting is enough.

| Key | Default | Meaning |
|---|---|---|
| `map_turn_card`, `map_arrival_line` | `1`, `1` | The iPhone's turn card and arrival line on the cockpit map. `0` leaves the map alone, useful with `turn_box`. Only until the turn box is chosen in the cockpit menu; after that the menu decides. |
| `map_speed_limit` | `1` | Ask the iPhone for its speed limit sign. |
| `map_area_large` | `500,155,940,410` | Picture area in the large-map view: left, top, width, height in the 1920x720 picture. The iPhone keeps its cards inside. |
| `map_area_small` | `624,158,672,400` | The same for the view with the large gauges. |
| `map_area_sport_large`, `map_area_sport_small` | `500,155,940,380`, `54,155,480,370` | The same for cockpits with the dial in the centre (Sport, Performance, e-tron). Android Auto's cockpit map uses the same four areas (`aa_view_insets`). |
| `map_area_sport_wide` | `500,155,1220,350` | The large map of those cockpits while the phone shows its own turn card on the right, i.e. without Audi's box over the map (CarPlay, and Android Auto through `aa_view_insets`). Card in the top right corner, arrival line above the speed. With the box over the map `map_area_sport_large` counts. |
| `map_size_mm` | `384,144` | Size of the picture in mm as told to the iPhone. Larger numbers make its cards and texts smaller. |
| `map_ports` | `6100,6200,7100` | Ports the iPhone may send the cockpit video to, tried in this order; Audi's firewall passes them anyway. When none is free the mod uses 6031, which it has to open itself. `0` goes straight to 6031. |
| `map_keyframe_ms` | `3000` | How often a full picture is requested; a damaged picture heals within that time. |
| `map_max_fps` | `60` | The most pictures a second the iPhone is asked for (15 to 60). `30` is the value up to beta 7, for a map that stutters or an MMI that gets slow with 60. |
| `map_view_anim_ms` | `0` | Animation time in ms (0 to 1000) the iPhone is told when the cockpit switches between large map and large gauges (issue #38). With `250` the iPhone blurs its map over; `0` looked better on an A6 C8. |
| `map_view_adjacent` | `0` | Trial (issue #38): `1` names the large map as the adjacent view while the large gauges show (empty while the large map shows), as Audi's own CarPlay does on MHI3 and luka-dev's MHI2Q version. `0` = always an empty list, as before. |
| `zoom_invert` | `1` | Direction of the steering-wheel roller. |
| `zoom_restore` | `0` | `1` remembers the zoom across reconnects and restarts (the default up to beta 7). The mod can only count roller steps, so the remembered zoom can be off. |
| `zoom_max` | `10` | The largest step count kept, with `zoom_restore=1`. |
| `zoom_per_view` | `1` | With `zoom_restore=1`: one zoom per cockpit view, or one for both (`0`). |
| `zoom_step_ms` | `600` | With `zoom_restore=1`: pause between two zoom steps after a view change, 50 to 2000. |

Fitting the picture: a card or the arrival line hidden at the bottom, lower the last number in steps of 20. Cut off on the left, raise the first number. Cut off on the right, lower the third.

## Files that start an action

These stay files of their own; they are no setting.

| File | What it does | Since |
|---|---|---|
| `uninstall.txt` | Runs the uninstaller instead: restores every file from `Update/Backup` on the card. | upstream |
| `diag.txt` | Diagnostic mode: the hooks only log, nothing is added to the phone connection, so no map shows. | upstream |
| `force_install.txt` | Skips the check of brand and software version. | upstream |
| `no_stub.txt` | Audi: do not install the stand-in for a class only Porsche units have. | upstream fork |
| `enable_carplay.txt`, `enable_carplay_hook.txt` | The original project's CarPlay turn hook on Audi, without the map. `enable_carplay.txt` is known not to work on Audi. | upstream fork |

## The single files from before

They keep working wherever `settings.txt` does not name the same thing. Most are empty files whose name is the switch. For what is on by default (the CarPlay map in the package; turn box, head-up display, flag and CarPlay calls on P2711 and P2873) taking the file away turns nothing off: set the line in `settings.txt` to `0`.

| File | Same as | Since |
|---|---|---|
| `enable_carplay_altscreen.txt` (in the package) | `carplay_map=1` | beta 1 |
| `altscreen_conf.txt` (template `altscreen_conf.example.txt`) | the `map_` and `zoom_` keys, under the hook's own names (`large`, `small`, `sport_large`, `sport_small`, `phys`, `turncard`, `eta`, `speedlimit`, `ports`, `keyframe_ms`, `max_fps`, `view_anim_ms`, `view_adjacent`, `zoom_...`). A file without any setting removes the installed settings. | beta 2 |
| `nav_box.txt` | `turn_box=1` | beta 5 |
| `nav_box_tabs.txt` | `turn_box_on_map=0`. A file of the test packages; the release no longer reads it, because that is the default. | test packages |
| `hud_arrows.txt` (a `2` as the first character: with the junction's other roads) | `hud_navigation=1` or `2` | beta 5 |
| `nav_flag.txt` | `destination_flag=1` | beta 5 |
| `carplay_turns.txt` | `carplay_turns=1` | beta 5 |
| `carplay_phone.txt` | `carplay_phone=1` | beta 6 |
| `cockpit_size.txt` (one line `WIDTHxHEIGHT`) | `cockpit_size=` | beta 5 |
| `daemon_log.txt` | `daemon_log=1` | upstream fork |
| `carplay_phone_log.txt` | `carplay_phone_log=1` | beta 6 |
| `park_sensors.txt` | `carplay_park_sensors=1` | test packages (on by default since beta 6) |
| `park_auto_camera.txt` | `park_auto_camera=1` | test packages |
| `park_reverse_view.txt` | `park_reverse_view=1` | test packages |
| `aa_view_insets.txt` | `aa_view_insets=1` | test packages (on by default since beta 7) |
| `aa_arrival.txt` | `aa_arrival=1` | test packages (on by default since 2026-12-14) |

## Android Auto: `config_overrides.txt` and `gal_env.txt`

Two files of the original project with their own formats, not part of `settings.txt`.

| File | For | Template in the package |
|---|---|---|
| `config_overrides.txt` | Android Auto map and turn-by-turn (`cluster_config.json`) | `config_overrides.example.txt` |
| `gal_env.txt` | The Android Auto hook's environment | `gal_env.example.txt` |

The package sets what the Audi cockpit needs (`gal_h264.codecRes=1080`, `gal_h264.mode="fill"`, `gal_h264.panY=0`, `GAL_CLUSTER_RES=1080`). The example files explain the rest; the reasons are in [audi-notes.md](audi-notes.md#fitting-the-map-to-the-e-trons-cockpit) and the keys of the turn-by-turn bridge in [porsche.md](porsche.md#configuration).

## Logs

The car copies its logs into `Logs` on the card whenever the card is inserted.

| File | From |
|---|---|
| `ClusterIntegration.log` | The installer: what it found and changed. Contains data about your MMI. |
| `altscreen-sessions.log` | The CarPlay map hook: one block per connection. |
| `altscreen-pf.log` | The watcher that opens the port for the cockpit video. |
| `hud-feed.log` | Turn box and head-up display (when one of them is on). |
| `_ModKit_Update.log` | LawPaul's ModKit. |
