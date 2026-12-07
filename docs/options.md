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
| `carplay_map` | `1` on, `0` off | CarPlay map in the cockpit (the iPhone's instrument-cluster video). On in the package. |
| `turn_box` | `1` on, `0` off | P2711 and P2873, on by default there: the phone's next turn in Audi's own cockpit box. Installs a hook in the navigation process. |
| `turn_box_on_map` | `0` (default), `1` | With `turn_box`: `0` = the box makes way while the cockpit shows the phone's map (CarPlay or Android Auto) and is there in the other tabs, `1` = the box in every tab. The cockpit menu's row **Turn Box on Map** switches the same thing while driving and wins once it was used (it then also asks CarPlay to leave its turn card and arrival line out). |
| `hud_navigation` | `0`, `1`, `2` | The phone's next turn on the head-up display. On P2711 and P2873 with arrow and distance (same hook as the box) and `1` by default; elsewhere off by default, and `1` gives the street name only. `2` also hands on the other roads of the junction, which Audi draws as short stubs around the arrow (untested on a car). |
| `destination_flag` | `1` on, `0` off | With `turn_box` or `hud_navigation` on P2711 and P2873, on by default there: Audi's picture with the flag for the last 200 m. |
| `turn_animation` | `1` where `turn_box` or `hud_navigation` is on by default (Audi P2711 and P2873 with Audi's navigation), `0`, metres | The phone's next turn as an animation (junction, filling arrow, "in 150 m") in Audi's box and on the head-up display, from 300 m before the turn (`1`) or from the given distance (20 to 5000). Otherwise they show Audi's own picture. `0` turns it off. Audi with its navigation only. |
| `carplay_turns` | `1`, `0` | CarPlay's turn data for the box and the head-up display. Comes by itself with `turn_box` or `hud_navigation`; the key only overrules that. |
| `carplay_phone` | `1` on, `0` off | P2711 and P2873 with the Audi JAR, on by default there: CarPlay calls in the cockpit's phone tab (the call with its name; answer, hang up and mute there and with the steering-wheel key), the cockpit's call popup with "mute ringtone", and the iPhone's signal and provider instead of Audi's note. Installs `ClusterIntegration_Phone.jar`; without it Audi's phone classes run unchanged. With `carplay_map` also `carplay_phone.so` in `dio_manager`: the iPhone's recents in the cockpit's call list (choosing one calls it through CarPlay) and mute for wireless CarPlay (iAP2 `MuteStatusUpdate`). Over SSH: `carplay_phone_off` next to the daemon keeps `carplay_phone.so` passive, `carplay_phone_nomute` turns off its mute only, `/tmp/carplay_popup_off` keeps the call popup away until the next restart. |
| `cockpit_size` | `1920x722`, `auto` | A fixed size for cars where the picture ends too early (Q3 with the Virtual Cockpit Plus). |
| `daemon_log` | `1` on, `0` off | The cluster daemon writes a detailed log (`cluster_daemon.log`). |
| `carplay_phone_log` | `1` on, `0` off (default) | With `carplay_phone`: the phone's detailed logs, `carplay-phone.log` in the ModKit log folder and `/tmp/carplay_phone.log`. `diag.txt` turns them on as well. Marker `cluster/carplay_phone_log`. |
| `turn_animation_rename` | `1` (default), `0` | For special cases, with `turn_animation` (only when asked for it in an issue): the navigation hook gives Audi's own box and head-up display windows the names `A20` and `A60`, which the display manager does not take, so the animation's windows stay in place. `0` leaves Audi's names; the animation then takes its place back whenever Audi's window returns. Marker `cluster/komo_rename`. |
| `carplay_park_sensors` | `1` on, `0` off | P2711 and P2873 with the Audi JAR, on by default there: CarPlay stays on the MMI beside Audi's parking-sensor popup instead of making way for Audi's menu. Camera, park assist and manoeuvre assist take the screen as before; after switching from the camera to the sensors, CarPlay comes back after 2 s. When the camera closes, the MMI shows CarPlay again instead of Audi's main menu. Installs `ClusterIntegration_ParkSensors.jar`; `0` removes it and Audi's rule applies. |
| `park_auto_camera` | `1` on, `0` off (default) | Option, needs `carplay_park_sensors`: when the parking sensors come on by themselves while driving slowly, Audi's camera button in the popup is pressed once for you (the parking control unit decides). |

The hook in the navigation process is written for the two builds of the navigation program it knows (P2711, P2873). On any other build the installer says so and changes nothing there.

### The CarPlay map

The iPhone reads these when it connects, so after the card ran, reconnecting is enough.

| Key | Default | Meaning |
|---|---|---|
| `map_turn_card`, `map_arrival_line` | `1`, `1` | The iPhone's turn card and arrival line on the cockpit map. `0` leaves the map alone, useful with `turn_box`. |
| `map_speed_limit` | `1` | Ask the iPhone for its speed limit sign. |
| `map_area_large` | `500,155,940,410` | Picture area in the large-map view: left, top, width, height in the 1920x720 picture. The iPhone keeps its cards inside. |
| `map_area_small` | `624,158,672,400` | The same for the view with the large gauges. |
| `map_area_sport_large`, `map_area_sport_small` | `500,155,940,380`, `54,155,480,370` | The same for cockpits with the dial in the centre (Sport, Performance, e-tron). |
| `map_size_mm` | `384,144` | Size of the picture in mm as told to the iPhone. Larger numbers make its cards and texts smaller. |
| `map_ports` | `6100,6200,7100` | Ports the iPhone may send the cockpit video to, tried in this order; Audi's firewall passes them anyway. When none is free the mod uses 6031, which it has to open itself. `0` goes straight to 6031. |
| `map_keyframe_ms` | `3000` | How often a full picture is requested; a damaged picture heals within that time. |
| `zoom_invert` | `1` | Direction of the steering-wheel roller. |
| `zoom_restore`, `zoom_max` | `1`, `10` | Remember the zoom across restarts, and the largest step count kept. |
| `zoom_per_view` | `1` | One zoom per cockpit view, or one for both (`0`). |
| `zoom_step_ms` | `600` | Pause between two zoom steps after a view change, 50 to 2000. |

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
| `altscreen_conf.txt` (template `altscreen_conf.example.txt`) | the `map_` and `zoom_` keys, under the hook's own names (`large`, `small`, `sport_large`, `sport_small`, `phys`, `turncard`, `eta`, `speedlimit`, `ports`, `keyframe_ms`, `zoom_...`). A file without any setting removes the installed settings. | beta 2 |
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
