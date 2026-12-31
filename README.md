# CarPlay and Android Auto map in the Audi virtual cockpit (MH2p)

Puts the phone's own navigation map into the Audi virtual cockpit, in place of the Audi map: Google Maps, Apple Maps or Waze through CarPlay, and Google Maps through Android Auto. It is the map the phone lays out for a car's instrument cluster, with turn card, distances and arrival time, and not a copy of the MMI screen. Installed from one SD card, removed the same way.

![Apple Maps through CarPlay in the cockpit of an A6 C8, the next turn in Audi's box on the right](docs/img/cockpit-a6c8-carplay.jpg)

*Apple Maps through CarPlay in an Audi A6 C8, the next turn in Audi's box.*

| ![The CarPlay map between the round dials of an S6 C8](docs/img/cockpit-s6-sport.jpg) | ![The CarPlay map in the Performance layout of an S6 C8](docs/img/cockpit-s6-performance.jpg) |
|---|---|
| *Between the round dials (S6 C8, layout Sport).* | *In the layout Performance.* |

> **Status: beta.** For MMI software `MH2p_…_P2711` and `MH2p_…_P2873`. Use at your own risk.
>
> **Download:** [Releases](https://github.com/CrEaK/mh2p-cluster/releases) · **Guide:** [English](docs/carplay-cockpit/GUIDE-EN.md) · [Deutsch](docs/carplay-cockpit/ANLEITUNG.md) · **Questions and reports:** [Issues](https://github.com/CrEaK/mh2p-cluster/issues)

This project is built on [fifthBro/mh2p-cluster](https://github.com/fifthBro/mh2p-cluster), which brought Android Auto and CarPlay navigation to the instrument cluster on Porsche PCM5. See [Thanks](#thanks).

## What you get

- **CarPlay map in the cockpit**, wireless or by cable, in the large-map view and between the large gauges, in the layouts Classic, Dynamic and Performance.
- **Android Auto map in the cockpit** (by cable), Google Maps across the full width.
- **Zoom with the steering-wheel roller** (CarPlay: Google Maps and Apple Maps; Waze ignores it).
- The map **stays in the cockpit** while the MMI shows the radio, the reverse camera or Audi menus (CarPlay).
- The map **follows day and night**.
- A **Smartphone Cockpit** submenu in the cockpit menu *Navigation* switches while driving: back to the Audi map, and on P2711 and P2873 who shows the next turn, the flag, the turn animation and the automatic camera.
- The Audi zoom scale and the traffic and satellite logos are hidden over the phone's map.
- LawPaul's NavCompassIgnore is included, so the cockpit does not switch to the compass when a route starts.

New in beta 8, on software P2711 and P2873:

- **Two fingers on the MMI screen**: zoom, rotate and tilt in CarPlay's map apps, from iOS 26, on without any setting (`carplay_multitouch=0` turns it off). Used on the development A6 (P2711) and on an S6 C8 (P2873).
- **Wired CarPlay with what wireless has**: the next turn in Audi's box, the turn animation, the iPhone's recent calls and favourites, and mute now work by cable too, on without any setting (`carplay_wired=0` turns it off). Driven with on the development A6 (P2711) and on one drive in a P2873 car with a head-up display.
- **CarPlay's cockpit map with up to 60 pictures a second** instead of 30. `map_max_fps=30` brings the old value back if a map stutters or the MMI gets slow.
- **The map moves together with the cockpit** when you change between the large map and the large gauges, and no longer jumps into place afterwards ([#38](https://github.com/CrEaK/mh2p-cluster/issues/38)).
- **No more dropouts 30 seconds after connecting**: CarPlay could end there while the MMI showed something else and the phone played no sound. The cockpit map also no longer runs seconds behind in the first minute after the MMI has started. Both checked with logs on the development A6.
- **The turn animation starts earlier at speed**: about 22 s before the turn (610 m at 100 km/h), and before motorway exits and forks from 96 km/h on at 2.1 km. The new row *Turn Animation From* in the cockpit menu sets the least distance: 300, 500, 800 or 1000 m. The start by speed ran on the development A6 (P2711), the motorway exit on an S6 C8 (P2873), both seen in the logs.
- **The bar of the turn animation starts full, or nearly so**: before, it was mostly grey from the start when a turn came up close, for example right after another one. Driven with on the development A6.
- **Audi's box and the head-up display no longer stay empty until the MMI restarts**: at a few starts the mod missed Audi's windows and had nothing to show between the turns. Reproduced and fixed on the computer; in the starts since, on the development A6 and on a P2873 car, the windows were always found.
- **Front view again when reverse gear goes out**: with *Auto Park Camera* on, the camera goes back to the front view by itself. Tried on the development A6.
- **The cockpit menu in Chinese** where the MMI is Chinese; not seen on a car yet.
- Roundabouts in apps that send only the number of the exit (Yandex Maps) no longer always show a U-turn ([#49](https://github.com/CrEaK/mh2p-cluster/issues/49)); not seen on a car yet.
- **Remembering the zoom is now off by default**: it is buggy and caused more trouble than it helped. `zoom_restore=1` turns it on again.
- **"External SDS" no longer stays in the cockpit's media tab after Siri** ([#46](https://github.com/CrEaK/mh2p-cluster/issues/46)). Tried on the development A6.
- **Android Auto's map no longer takes a Porsche's settings on an Audi** whose model numbers match one ([#68](https://github.com/CrEaK/mh2p-cluster/issues/68)): there the map could stay narrower than the cockpit. Not seen on a car yet.
- The first turn of the steering-wheel roller after the MMI has started counts ([#40](https://github.com/CrEaK/mh2p-cluster/issues/40)).
- **EV routing** (the trial, `ev_routing=1`) also works in cars set to kilometres. A driver has confirmed the same change on an e-tron on P2711 ([#59](https://github.com/CrEaK/mh2p-cluster/issues/59)).

New in beta 7, on software P2711 and P2873:

- **Smartphone Cockpit submenu**: the second row of the cockpit menu *Navigation*, below "Map", opens a list with everything the mod can switch while driving. It replaces the two checkbox rows of beta 6 and is there without a phone as well. Its rows: *Smartphone Map*, the choice *Route Info on Map*, *Destination Flag*, *Turn Animation* and *Auto Park Camera*, in German where the MMI is German.
- **Route Info on Map** has four choices: *Phone Only* (the phone's turn card on its map, Audi's box in the other cockpit tabs; the default), *Phone and Audi* (Audi's box over the phone's map and CarPlay's turn card at the top centre), *Audi Only* (Audi's box everywhere, CarPlay leaves its turn card and arrival line out) and *Audi Hint Off Everywhere* (the phone's turn card on its map, no box).
- The submenu ran with CarPlay on the development A6 (P2711), on an S6 C8 (P2873) and on an A6 C8 with the Asian software (P2873), and with Android Auto on a car on P2873. With Android Auto *Audi Only* takes Google's turn card off the cockpit map as well (`aa_arrival`, on by default) and gives the map the view's own area with Google's arrival line at its bottom (`aa_arrival_line=0` pushes the line below the cockpit); with `aa_arrival=0` Google's card stays, so *Audi Only* and *Phone and Audi* look the same there.
- **Asian software** (`MH2p_AS_AUG35_P2873` and `MH2p_AS_AUG35_P2711`, Audi's navigation by ALPINE): the phone's next turn in Audi's box and the turn animation, with wireless CarPlay, seen with logs on three A6 C8, two on P2873 and one on P2711 ([#23](https://github.com/CrEaK/mh2p-cluster/issues/23), [#44](https://github.com/CrEaK/mh2p-cluster/issues/44)). With beta 8 both are reported by cable too, on an A6L on P2711 with Amap ([#70](https://github.com/CrEaK/mh2p-cluster/issues/70)) and on an A6 C8 on P2873 ([#23](https://github.com/CrEaK/mh2p-cluster/issues/23)), without logs. The Smartphone Cockpit submenu sits in place of Audi's auto zoom submenu there; it ran with logs on one car so far (P2873). The head-up display arrow does not come there yet.
- **Android Auto's cockpit map follows the cockpit view** (`aa_view_insets`, on by default): the large map, the view with the large gauges and the small window of the Performance layout each get their own layout from the phone. Seen on the development A6 (P2711) with a Pixel 7 in the large map and the view with the large gauges; the Performance windows not on a car yet. On one OPPO phone it froze Android Auto, see [Known limits](#known-limits).
- **Android Auto's arrival time in Audi's box** (`aa_arrival`, on by default), seen on the development A6 and on a car on P2873.
- **Audi's navigation takes over while CarPlay guides**: start a route in Audi's navigation while the phone guides, and Audi's box and now also the head-up display show Audi's guidance. Seen with logs on FranzMaier's car (P2873).
- **Rear view in reverse gear**: with *Auto Park Camera* on (or `park_auto_camera=1`), engaging reverse gear while the camera shows the front view presses Audi's own rear view button once. Warning tones and the sensor popup stay as they are. The rear view in reverse gear ran on the development A6 (P2711); that it comes with *Auto Park Camera* has only been checked on the computer so far. `park_reverse_view=1` switches it on alone.
- The turn animation also comes on cars whose box or head-up display windows Audi sets up differently (FranzMaier's car, P2873, with logs; one on P2711 by report).
- Miles read "1.2 mi" instead of "1,2 mi" in the box and on the head-up display where the MMI's decimal mark cannot be read ([#24](https://github.com/CrEaK/mh2p-cluster/pull/24)).
- The cockpit's call list no longer shows the calls of the previous connection after the iPhone connects again.
- **EV routing, a trial**, off unless `ev_routing=1`: Apple Maps gets an e-tron as an electric vehicle, with state of charge and range, for the battery on arrival and charging stops. By andy83-projects, developed on his e-tron 55 (US, P2873). See [src/evroute/README.md](src/evroute/README.md).

![Apple Maps through CarPlay on the MMI of an e-tron, the arrival card shows 79% battery on arrival](docs/img/carplay-ev-routing.jpg)

*EV routing: Apple Maps on the MMI with the battery level on arrival (e-tron, andy83-projects). The picture was processed with an image model before it was posted and is not an untouched photo.*

New in beta 6, on software P2711 and P2873:

- **CarPlay calls in the cockpit's phone tab**, on without any setting, in place of Audi's note "Your iPhone is in Apple CarPlay mode". The call shows with name, state and duration; answer, decline, end it and mute the microphone from the steering wheel or the cockpit. Audi's call popup comes up in the cockpit for an incoming CarPlay call, with "mute ringtone". The status bar shows the iPhone's signal and provider.
- Also **the iPhone's recent calls and favourites** in the cockpit's call list and favourites list (the favourites through the options menu of the phone tab). Choosing one calls it through CarPlay.
- **Turn animation**, on without any setting where the turn box or the head-up display arrow is: shortly before a turn Audi's box, and the head-up display, show the junction with an arrow and a bar that empties towards the turn, much like Audi's own guidance. Needs Audi's own navigation on the unit.
- **CarPlay stays beside the parking sensors**, on without any setting: when Audi shows only the sensor picture on the right half of the MMI, CarPlay stays on the left instead of making way. Camera and park assist take the screen as before, and after the camera the MMI goes back to CarPlay instead of Audi's main menu. As an option (`park_auto_camera=1`) the camera opens by itself when the sensors come on while driving slowly.
- **Audi's box over the phone's map** as an option: the box stays over the phone's map and CarPlay leaves out its own turn card and arrival line. It switches on the running connection and is kept (in beta 6 the checkbox row *Turn Box on Map*, now the choice *Audi Only* in the submenu above).
- The distance to a turn 20 km or more away is shown in whole kilometres (seen on tester-02's S6).

| ![The turn animation in Audi's box: the exit, the lanes and the bar that empties towards the turn](docs/img/cockpit-a6-turn-animation.jpg) | ![The turn animation on the head-up display: arrow, bar and street](docs/img/hud-turn-animation.jpg) |
|---|---|
| *The turn animation in Audi's box: the exit, the lanes (CarPlay only: Android Auto gives no lane data) and a bar that empties towards the turn (A6 C8).* | *The same on the head-up display: arrow, bar and street (Q8, Alex1907).* |

New in beta 5, on software P2711 and P2873, and on without any setting:

- **The phone's next turn in Audi's own box** next to the right dial (arrow, distance, street, arrival time), in the cockpit tabs that show no map. While the cockpit shows the phone's map the box makes way, the iPhone draws its own turn card there. With CarPlay and with Android Auto.
- **Arrow and distance on the head-up display.**
- **Audi's picture with the flag** for the last 200 m before the destination.

Each of them can be turned off in `settings.txt`, see [Options](#options).

| ![The phone's next turn in Audi's box next to the right dial](docs/img/cockpit-s6-turn-box.jpg) | ![Arrow, distance and street on the head-up display](docs/img/hud-s6-arrow.jpg) |
|---|---|
| *Audi's box with the phone's data: arrival time and distance to go, below them the next turn.* | *Arrow, distance and street on the head-up display.* |

Also new in beta 5:

- **One settings file** on the card, `settings.txt`, in place of single switch files. Every value is explained in the file.
- The cockpit video uses a port Audi's firewall already passes. That closes a gap in which the map sometimes did not come after connecting.
- Switches for what the iPhone draws on the cockpit map (its turn card, its arrival line), and a fixed cockpit size for cars where the picture ends too early (Q3 with the Virtual Cockpit Plus).

## Tested vehicles

Where the map has been reported in the cockpit so far. A tick means it shows there and was driven with.

| Car | MMI software | CarPlay map | Android Auto map | Notes |
|---|---|---|---|---|
| [A6 (C8)](docs/tested-vehicles.md#a6-c8) | P2711, P2873 | ✓ | ✓ | also on the Asian software |
| [A7 (C8)](docs/tested-vehicles.md#a7-c8) | P2711 | ✓ | ✓ | |
| [S6 (C8)](docs/tested-vehicles.md#s6-c8) | P2873 | ✓ | not reported | |
| [RS6 (C8)](docs/tested-vehicles.md#rs6-c8) | P2873 | not reported | ✓ | |
| [A8 (D5)](docs/tested-vehicles.md#a8-d5) | P2873 | not reported | ✓ | |
| [S8 (D5)](docs/tested-vehicles.md#s8-d5) | P2873 | not reported | ✓ | |
| [e-tron](docs/tested-vehicles.md#e-tron) | P2711, P2873 | ✓ | ✓ | also on the Asian software |
| [Q3 (F3)](docs/tested-vehicles.md#q3-f3) | P2711, P2873 | ✓ | ✓ | 12.3" cockpit; CarPlay reported with `cockpit_size=1920x722`, on two cars without it |
| [Q7](docs/tested-vehicles.md#q7) | P2711, P2873 | ✓ | ✓ | |
| [Q8](docs/tested-vehicles.md#q8) | P2711, P2873 | ✓ | ✓ | Android Auto reported on beta 7 with `fill` set by hand in `cluster_config.json` |

Each car links to its reports in [docs/tested-vehicles.md](docs/tested-vehicles.md): who reported it, with which beta, wireless or by cable, and what else ran.

The mod depends on the last part of the MMI software version, P2711 or P2873. The full name reads, for example, `MH2p_ER_AUG35_P2711`. Reports have come from European (`ER`) and US (`US`) units and from the Asian software.

**Asian software** (`MH2p_AS_…`, Audi's navigation by ALPINE) is a case of its own. The map runs there on A6 C8 and e-tron, and the phone's turn in Audi's box and the turn animation have been seen with logs on three A6 C8. The head-up display arrow does not come there yet.

Known not to work: a unit where another patch replaced the MMI's start program, so the SD ModKit cannot set up its part that runs at every boot ([#9](https://github.com/CrEaK/mh2p-cluster/issues/9)).

The turn box, the head-up display arrow, CarPlay calls, CarPlay beside the parking sensors and the turn animation have run on fewer cars than the map: [which parts ran where](docs/tested-vehicles.md#which-parts-ran-where).

**Your car is not in the list?** If it works, or does not, please open an [issue](https://github.com/CrEaK/mh2p-cluster/issues) with car, model year, MMI software version and phone, and it goes into the list. On other software versions than P2711 and P2873 CarPlay keeps working, but the cockpit keeps the Audi map: each version has to be checked against its own files first. If you want to help with yours, contact me through an issue.

## Install

Short version; the [guide](docs/carplay-cockpit/GUIDE-EN.md) has every step ([Deutsch](docs/carplay-cockpit/ANLEITUNG.md)).

1. Check the MMI software version under *Settings → System information → Version*. It must say `MH2p_…_P2711` or `MH2p_…_P2873`.
2. Download the zip of the latest [release](https://github.com/CrEaK/mh2p-cluster/releases) and unzip its **contents** onto an empty FAT32 SD card.
3. Ignition on, insert the card. The MMI restarts and installs. When it says it will restart normally and the screen goes black, pull the card out.
4. Connect the phone and start a route.
5. **Keep the card.** It holds the backups that are needed to uninstall.

Everything works without any setting: the map, and on P2711 and P2873 the turn box, the head-up display arrow, the flag, the turn animation, CarPlay calls in the cockpit and CarPlay beside the parking sensors. To turn a part off or change it, see Options.

To update, unzip the new version over the same card and insert it again.

## Options

Nothing has to be set. To change something, one file does it: copy `Mods/ClusterIntegration/settings.example.txt` on the card to `settings.txt`, remove the `#` in front of a line, set the value, and insert the card again. The file explains every value. The ones most people need:

| Line in `settings.txt` | What it does |
|---|---|
| `carplay_map=1` | The CarPlay map in the cockpit. On without the file; `0` turns it off. |
| `turn_box=0` | Turns off the phone's next turn in Audi's box next to the right dial (on by default on P2711 and P2873). |
| `turn_box_on_map=1` | Shows the box in every cockpit tab. By default it makes way while the cockpit shows the phone's map and stays in the other tabs. The choice *Route Info on Map* in the cockpit's *Smartphone Cockpit* submenu switches the same while driving. |
| `hud_navigation=0` | Turns off arrow and distance on the head-up display (on by default on P2711 and P2873). |
| `destination_flag=0` | Turns off Audi's picture with the flag near the destination. |
| `carplay_phone=0` | Turns off CarPlay calls in the cockpit; the phone tab is Audi's again (on by default on P2711 and P2873). |
| `carplay_multitouch=0` | Turns off two-finger zoom, rotate and tilt for CarPlay on the MMI screen (on by default on P2711 and P2873 with the CarPlay map). |
| `turn_animation=0` | Turns off the turn animation (on by default with the box or the head-up display arrow). A number from 20 to 5000 sets the least distance in metres before the turn (300 by default); at speed it starts earlier. |
| `carplay_park_sensors=0` | Audi's parking rule again: CarPlay makes way for the sensor picture, Audi's main menu after the camera (on by default on P2711 and P2873). |
| `park_auto_camera=1` | The camera opens by itself when the parking sensors come on while driving slowly, shows the rear view when you engage reverse gear, and the front view again when you leave it. |
| `map_max_fps=30` | CarPlay's cockpit map with 30 pictures a second, as up to beta 7. |
| `zoom_restore=1` | Remembers the zoom of the cockpit map across reconnects and for each cockpit view, as up to beta 7 (off by default). |
| `aa_view_insets=0` | Android Auto's cockpit map keeps the layout of the connection, as in beta 6. Only if Android Auto freezes after view changes. |
| `ev_routing=1` | Trial: EV routing in Apple Maps for an e-tron, see above. |
| `map_turn_card=0`, `map_arrival_line=0` | Leave the cockpit map free of the iPhone's own turn card and arrival line, useful with the box. |
| `map_area_large=…`, `map_area_small=…` | Fit the picture when your cockpit hides part of the iPhone's cards. |
| `cockpit_menu=0` | No *Smartphone Cockpit* submenu; the two checkbox rows of beta 6 are back in the navigation menu, and what the submenu stored does not count. |

`settings.txt` decides what is installed; the submenu in the cockpit switches what is installed off and on again. Once a row was used there, it counts instead of the line in `settings.txt` until it is switched back in the cockpit, also after an update.

An update does not overwrite your `settings.txt`. The single files of earlier versions (`enable_carplay_altscreen.txt`, `altscreen_conf.txt`) keep working. Every setting and file: [docs/options.md](docs/options.md).

The turn box, the head-up display arrow and the flag put a small hook into Audi's navigation program. If the Audi navigation does not behave as before, set `turn_box=0`, `hud_navigation=0` and `destination_flag=0` and insert the card again: that takes the hook out, and the map stays.

## Remove

- **Only the CarPlay map:** `carplay_map=0` in `settings.txt`, insert the card again.
- **Only the turn box, the head-up display or the flag:** set `turn_box=0`, `hud_navigation=0` or `destination_flag=0` in `settings.txt`, insert the card again.
- **Only the CarPlay calls in the cockpit:** `carplay_phone=0` in `settings.txt`, insert the card again. Audi's phone classes then run unchanged.
- **Everything:** create an empty file `uninstall.txt` in `Mods/ClusterIntegration` and insert the card again. NavCompassIgnore stays; an `uninstall.txt` in `Mods/NavCompassIgnore` removes it too.

## Reporting a problem

Open an [issue](https://github.com/CrEaK/mh2p-cluster/issues) with:

- car, model year and MMI software version
- phone and iOS or Android version, CarPlay wireless or by cable
- what happens, ideally with a photo
- the folder `Logs` from the card. The car copies its logs to the card whenever the card is inserted, so after a problem while driving insert it once more. Look through the files first: `ClusterIntegration.log` contains data about your MMI.

For a problem with calls in the cockpit, put `carplay_phone_log=1` into `settings.txt`, insert the card, make the call again, and insert the card once more. `carplay-phone.log` then has what happened, with counts and lengths only, no names or numbers.

## Known limits

- Only P2711 and P2873 so far, in Europe, the US and the Asian versions (`MH2p_AS_…`). On the Asian software the head-up display arrow does not come yet.
- The iPhone never reports its zoom back, the mod counts roller steps. With `zoom_restore=1` the remembered zoom can therefore be off; zoom once by hand and it is remembered again.
- Android Auto's cockpit map goes off while the MMI shows something else, and since beta 7 it is dark by day too.
- After a change between the large map and the large gauges Audi's box can take a second or two to come back, and while the car stands it can stay empty until you drive on. The cause is known, the fix comes with the next version.
- Waze sends no turns to the car, so the box and the head-up display stay empty with it.
- Android Auto: the cockpit map follows the cockpit view. On one phone (OPPO Find X9 Ultra, Android Auto 18.3) Android Auto froze on both screens after a few view changes. If that happens to you, put `aa_view_insets=0` into `settings.txt`: the map then keeps the layout of the connection, as in beta 6, and one layout serves both cockpit views.
- Android Auto: the picture can smear on some cars ([#4](https://github.com/CrEaK/mh2p-cluster/issues/4)).
- If the CarPlay map does not come after connecting, reconnect, and please report it.
- Android Auto has had less testing than CarPlay. Once, on leaving Android Auto, the MMI stayed black until the cable was pulled; it did not happen again. Please report it if you see it.
- By cable CarPlay did not start on two connections of the development A6 with the beta 8 bridge for wired CarPlay; plugging the cable in again helped, and in a later test 7 connections in a row with it were fine. Whether the bridge is the cause is open. If it happens to you often, put `carplay_wired=0` into `settings.txt` (by cable then only the map and the calls work) and please report it.
- The turn animation needs Audi's own navigation on the unit. On P2873 it has run on one car with a head-up display so far.
- CarPlay calls in the cockpit: no contact pictures, no holding or swapping calls (CarPlay offers neither in the cockpit), and a second incoming call during a call is not shown in the cockpit. iOS hands a car at most 12 recent calls and leaves out calls of other apps (WhatsApp, for one). FaceTime favourites and favourites with only a mail address are not listed.
- The turn box, the head-up display arrow and the flag need the hook in the navigation program and so work on P2711 and P2873 only. On the head-up display of other versions only the street name appears.
- If Audi's box still stays empty until the MMI restarts (beta 8 has a fix for it), please report it with the logs.
- On some P2711 cars the phone tab shows "Please check SIM card" with the mod ([#50](https://github.com/CrEaK/mh2p-cluster/issues/50), [#51](https://github.com/CrEaK/mh2p-cluster/issues/51)). `carplay_phone=0` in `settings.txt` brings Audi's own phone tab back; logs with `carplay_phone_log=1` are welcome.
- The smaller 10.25" cockpit shows no phone map; the turn box works there ([#6](https://github.com/CrEaK/mh2p-cluster/issues/6), [#50](https://github.com/CrEaK/mh2p-cluster/issues/50)).
- CarPlay through an adapter or a smartbox gets no cockpit map, and the CarPlay screen on the MMI can look wrong with the mod. `carplay_map=0` brings the normal layout back ([#20](https://github.com/CrEaK/mh2p-cluster/issues/20), [#53](https://github.com/CrEaK/mh2p-cluster/issues/53)).
- Cars without Audi's navigation activated have not been tested ([#51](https://github.com/CrEaK/mh2p-cluster/issues/51)).

## How it works, and more

- [docs/how-it-works.md](docs/how-it-works.md): the parts and how they fit together
- [docs/options.md](docs/options.md): every file on the card and every setting
- [docs/tested-vehicles.md](docs/tested-vehicles.md): every reported car, with its software, what ran and who reported it
- [docs/audi-notes.md](docs/audi-notes.md): the detailed technical record of the Audi work, car by car and date by date
- [docs/development.md](docs/development.md): building and testing
- [docs/porsche.md](docs/porsche.md): the original project's README for Porsche PCM5

## Thanks

**fifthBro** made this possible. [fifthBro/mh2p-cluster](https://github.com/fifthBro/mh2p-cluster) is the original project: the bridge from Android Auto and CarPlay navigation to the instrument cluster on Porsche PCM5, with its Java integration, the Android Auto hook, the CarPlay turn hook, the cluster video daemon and the installer. This fork runs on that code and those programs every day; the Audi work only adds to it. fifthBro's [mh2p-ssh-access](https://github.com/fifthBro/mh2p-ssh-access) is what made developing in the car practical. Thank you.

Also:

- **jonny190** for the Audi e-tron port this fork started from: the installer for the Audi unit's trimmed tool set, the stand-in class, the splash and cluster entry tools and the test harness. https://github.com/jonny190/mh2p-cluster
- **Bhushan Ahire (bhushangahire)** for the Audi Q7 profile: `KombiMapGuard`, the decoder ring-start and single-daemon fixes, and the cluster entry that reaches the phone. https://github.com/bhushangahire/mh2p-cluster
- **LawPaul** for the MH2p SD ModKit, which installs all of this, and for NavCompassIgnore. The ModKit is included unchanged; in NavCompassIgnore two small classes are changed so that Siri's end reaches the MMI (`modkit/navcompass/`). https://lawpaul.github.io/MH2p_SD_ModKit_Site/
- **luka-dev** for mib2q-carplay-rgi: its protocol knowledge for CarPlay's map and calls, the QNX toolchain image, and its turn renderer `maneuver_render`, which draws the turn animation here (GPL-3.0-or-later, adapted for the MH2p in `src/maneuver_render/`, see its `NOTICE.txt`). https://github.com/luka-dev/mib2q-carplay-rgi/
- **OneB1t** (Android Auto and VNC to MIB2 rendering, https://github.com/OneB1t/VcMOSTRenderMqb), **adi961** (turn-by-turn to the virtual cockpit, https://github.com/adi961/mib2-android-auto-vc) and **litdreams10** (platform knowledge, Android Auto testing), credited by the original project.
- **domihirtl** for one zoom per cockpit view.
- **fantao888** for the front view after reverse gear, the Chinese menu texts, and the turn animation's distance in the menu and by speed, each with a first version of the code.
- **Yasar** for the dumps from a P2873 unit. Without them that software version would not be supported.
- **Alex1907** for testing the head-up display over many rounds, with photos and logs each time.
- **Treuce** and **tearfalls1987** for testing and field notes on P2873.
- Everyone who tested, sent logs, photos and dumps: brian06100227, pbalazaar, ap-hyperbole, Eazyeric911, Lucain872, RayaneAm, tester-02, ImSundee, holyglory0215, CrociStrike030, tod-irl, andy83-projects, robinpalmberg97-pixel, yh49fnkzmh-design, Gorgos3, carlomaiorano1987-cmd, KimioN42, rikypessia-jpg, gwaysama, Amrit-Padda, auster80, hma675ytp-afk, ItsMeShotgun and others.

The Audi A6 C8 work in this fork (CarPlay map video, the hand-back to the Audi map, steering-wheel zoom, cockpit layouts, the turn box and the head-up display arrow, the turn animation, CarPlay calls in the cockpit, CarPlay beside the parking sensors) is by [CrEaK](https://github.com/CrEaK).

## Licence

Free and not for sale. The project is under [CC BY-NC-SA 4.0](LICENSE.md), like the original. Parts written for this fork are GPL-3.0-or-later where their file headers say so: `src/altscreen/`, `src/navhook/`, `src/carplay_phone/`, `src/multitouch/`, `src/carplay_wired/`, and Java classes under `lsd/` such as `nav/HudTurnFeed.java`, `nav/TurnAnimation.java`, the `nav/CarPlay…` phone classes and the Audi classes they change. `src/maneuver_render/` is luka-dev's renderer under GPL-3.0-or-later with our MH2p parts, see its `NOTICE.txt` and `COPYING`; its distance font is Barlow under the SIL Open Font License 1.1 (`mh2p/font/OFL.txt`, in the package `FONT-OFL.txt`).

*Not affiliated with Porsche, Volkswagen, Audi, Apple or Google.*
