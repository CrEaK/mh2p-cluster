# CarPlay in the Virtual Cockpit – test version

This package puts the CarPlay map (Google Maps or Apple Maps) into the Virtual Cockpit, where
the Audi map normally is, and since beta 6 CarPlay calls into the cockpit's phone tab. Developed and tested in an A6 C8; testers report it working in other
A6, an S6, a Q8, a Q3 and an e-tron. **Use at your own risk.**

## Requirements

- **Check the MMI software version:** in the MMI under *Settings → System information →
  Version* (or similar). It must say `MH2p_…_P2711` or `MH2p_…_P2873`. On other versions,
  please get in touch first. CarPlay keeps working there, but nothing shows up in the cockpit.
- **CarPlay** already works, wireless or by cable. The mod works with both.
- **SD card** (or USB stick, if your car accepts ModKit updates from a stick), formatted as
  FAT32.
- **Included:** LawPaul's *NavCompassIgnore* mod (folder `Mods/NavCompassIgnore`,
  https://github.com/LawPaul/MH2p_NavCompassIgnore). Without it the cockpit switches to the
  compass as soon as a route starts in CarPlay, and then no map is shown. If you already have
  it, it is replaced by the version on the card, which no longer hides the end of Siri from
  the MMI.

## Install

1. Unzip the **contents** of the zip file straight onto the empty card. Afterwards the top
   level holds the folders `Data`, `Logs`, `Meta`, `Mods`.
   **On a Mac:** macOS adds hidden files starting with `._` when it copies onto the card, and
   the MMI then refuses the card ("Error: the update data is not compatible"). After copying,
   delete them in Terminal with `find /Volumes/<card name> -name '._*' -delete` and eject the
   card without opening it in Finder again.
2. Ignition on (ideally with the engine running), insert the card. The MMI restarts and
   installs. At the end it says it will now restart normally, and the screen goes black. Pull
   the card out at that point. The MMI then starts as usual.
3. **Do not delete or overwrite the card afterwards.** It holds the backups
   (`Mods/ClusterIntegration/Update/Backup`) that are needed to uninstall.

Everything is on without any setting: the CarPlay map, and on software `P2711` and `P2873` the
phone's next turn in Audi's box and on the head-up display, the turn animation, CarPlay calls
in the cockpit and CarPlay beside the parking sensors. To
turn a part off or change it, see *Settings*.

## Update to a new version

Do not uninstall first. Unzip the contents of the new zip onto the **same** card and let it
replace existing files; do not delete `Mods/ClusterIntegration/Update/Backup` (the zip has no such
folder, so it stays). Then insert the card as for the install. The installer sees what is already
installed and only replaces what changed. Your own `settings.txt` stays as it is.

## Use

- Connect the iPhone and open Google Maps or Apple Maps in CarPlay.
- In the cockpit, choose the map view, i.e. where the Audi map usually is. After a few seconds
  the CarPlay map appears.
- The steering-wheel roller zooms the map (Google Maps and Apple Maps; Waze ignores it). Both
  cockpit layouts (large map / large gauges) work.
- After connecting, the map starts at the iPhone's own zoom, and both views share the zoom you
  set (new in beta 8). Up to beta 7 the mod remembered the zoom and set it again, which was
  often off. `zoom_restore=1` in `settings.txt` brings that back, with a zoom of its own for
  each view.
- The cockpit layouts *Classic*, *Dynamic* and *Performance* (S and RS models) are followed
  automatically; about a second after you change the layout the map fits it.
- The cockpit map switches between day and night together with CarPlay on the MMI.
- The iPhone is asked to show its speed limit sign on the cockpit map. A tester sees it with
  Apple Maps while a route runs, next to the turn card; Google Maps showed none. Whether a sign
  appears is up to the app.
- The CarPlay map stays in the cockpit while the MMI shows something else, for example the
  radio, the reverse camera or the Audi navigation.
- **Switching in the cockpit:** the cockpit menu *Navigation* has a row **Smartphone Cockpit**
  with the mod's switches, see the next section.
- The Audi map's zoom display at the bottom (magnifier, "400 m"), the traffic logo at the
  bottom left ("TMC") and the satellite map logo ("Google") are hidden while the CarPlay map
  is shown. Altitude, street and compass stay.
- **Android Auto (wired):** Google Maps appears in the cockpit as well, across the full width:
  arrow in the centre, turn card at the top, arrival line at the bottom, clear of the dials
  in both views. The roller does not zoom it; Google Maps zooms by itself there. Android Auto
  has had less testing than CarPlay; reports are welcome.
- **Android Auto follows the cockpit view** (new in beta 7): the large map, the view with the
  large gauges and the small window of the Performance layout each get their own layout. On
  one OPPO phone that froze Android Auto on both screens after a few view changes. If that
  happens to you, put `aa_view_insets=0` into `settings.txt`: the map then keeps one layout for
  both views, as in beta 6.

## The Smartphone Cockpit menu (new in beta 7)

The cockpit menu *Navigation* has a row **Smartphone Cockpit**, the second one, below "Map". It
is always there, also without a phone, and opens a list with everything the mod can switch
while driving. In beta 6 these were two checkbox rows in the navigation menu itself
(*Smartphone Map* and *Turn Box on Map*). The rows are in German where the MMI is German, in
Chinese where it is Chinese (new in beta 8) and in English otherwise. A part that is not installed has no row.

| Row | What it does |
|---|---|
| **Smartphone Map** | Checked: the phone's map in the cockpit. Unchecked: the Audi map. |
| **Route Info on Map** | Who shows the next turn, one of the four choices below. |
| **Destination Flag** | Audi's picture with the flag near the destination; takes effect at the next arrival. |
| **Turn Animation** | The junction with the arrow shortly before a turn. |
| **Turn Animation From** (new in beta 8) | The least distance at which it starts: 300, 500, 800 or 1000 m. At speed it starts earlier. |
| **Auto Park Camera** | The camera opens by itself when the parking sensors come on while driving slowly (CarPlay). Off unless you switch it on. |

The four choices of **Route Info on Map**:

| Choice | On the phone's map | In the other cockpit tabs |
|---|---|---|
| **Phone Only** (the default) | the phone's own turn card | Audi's box |
| **Phone and Audi** | Audi's box, and CarPlay's turn card at the top centre | Audi's box |
| **Audi Only** | Audi's box; CarPlay leaves its turn card and arrival line out | Audi's box |
| **Audi Hint Off Everywhere** | the phone's own turn card | nothing |

- Every row switches on the running connection and is kept across restarts and updates. Once a
  row was used, it counts instead of the line in `settings.txt` until you switch it back in
  the cockpit.
- The menu switches what is installed off and on again. To take a part out of the car, use
  `settings.txt` (see below).
- Right after connecting, CarPlay's turn card can show for about a second.
- With Android Auto *Audi Only* takes Google's turn card off the cockpit map as well
  (`aa_arrival`, on by default). That is decided when the phone connects: a change while driving
  switches the turn card at the next connection. With `aa_arrival=0` in `settings.txt` it stays,
  and *Audi Only* and *Phone and Audi* look the same there.
- With Android Auto *Audi Only* leaves Google's arrival line at the bottom of the map, which gets
  the view's area. `aa_arrival_line=0` in `settings.txt` pushes the line below the cockpit; with a
  route the car then sits at the very bottom.
- In the view with the large gauges a row shows about 19 characters. "Smartphone Cockpit" is
  cut off there, the rows below it fit.
- `cockpit_menu=0` in `settings.txt` takes the submenu away; the two checkbox rows of beta 6
  are back then.
- On units of the regions Japan, China, Korea and Taiwan the submenu sits in place of Audi's
  auto zoom submenu, which those units do not show; Audi's own menu of warnings stays. Tried in
  an A6 C8 with the Asian software P2873.
- Tried with CarPlay in an A6 C8 on P2711 and an S6 C8 on P2873, with Android Auto in a car
  on P2873.

## Calls in the cockpit (new in beta 6)

For software `P2711` and `P2873`, on without any setting. Instead of Audi's note "Your iPhone is
in Apple CarPlay mode", the cockpit's phone tab works with CarPlay much as with a Bluetooth phone:

- A CarPlay call shows in the phone tab with name, state and duration, outgoing and incoming.
- An incoming call brings up Audi's call popup in the cockpit: answer, decline, "Mute
  ringtone". The phone key on the steering wheel answers and ends calls as before. After
  answering, the cockpit changes to the phone tab.
- During a call the phone tab's menu ends the call, and "Microphone mute" mutes it; the iPhone
  shows it as muted too.
- The status bar shows the iPhone's signal bars and provider.
- The call list of the phone tab shows the iPhone's recent calls, and the
  phone tab's menu (the menu button on the steering wheel, as with a Bluetooth phone) leads to
  "Favourites" with the iPhone's favourites. Choosing an entry calls it through CarPlay; so
  does the phone key while the call list is open.
- When CarPlay ends, the cockpit shows the Bluetooth phone, its lists and Audi's own favourites
  again.

What it cannot do:

- No contact pictures. No holding or swapping calls (CarPlay offers neither in the cockpit). A
  second incoming call during a call is not shown in the cockpit.
- iOS hands a car at most 12 recent calls and leaves out calls of other apps (WhatsApp, for
  one). FaceTime favourites and favourites with only a mail address are not listed.
- Tested in an A6 C8 on P2711 and an S6 C8 on P2873 (calls, call list and favourites).
  Reports from other cars are very welcome.

## Settings (optional)

One file sets everything. On the card, copy `Mods/ClusterIntegration/settings.example.txt` to
`settings.txt` in the same folder. Each setting is a line with a `#` in front; remove the `#`,
set the value, save, and insert the card again as for the install. The file explains every
value, and the installer's log (`Logs/ClusterIntegration.log`) lists what it read.

A line that stays commented out changes nothing: the mod then uses its default. An update does not overwrite your
`settings.txt`. The single files of earlier versions (`enable_carplay_altscreen.txt`,
`altscreen_conf.txt`) keep working; a line in `settings.txt` wins over them.

### The next turn in Audi's box and on the head-up display

For software `P2711` and `P2873`, and on there without any setting:

- **The box:** the phone's next turn in Audi's own box next to the right dial, with arrow,
  distance, street and arrival time. With CarPlay and with Android Auto. It shows in the
  cockpit tabs without a map. While the cockpit shows the phone's map the box makes way,
  because the iPhone draws its own turn card there. *Route Info on Map* in the cockpit menu
  changes that while driving.
- **Head-up display:** arrow and distance.
- **Flag:** Audi's picture with the flag for the last 200 m before the destination.

To change that:

| Line in `settings.txt` | What it does |
|---|---|
| `turn_box=0` | No box. |
| `turn_box_on_map=1` | The box in every cockpit tab, also over the phone's map (the choice *Audi Only* under *Route Info on Map* does the same while driving). |
| `hud_navigation=0` | Nothing on the head-up display. |
| `destination_flag=0` | No flag, the arrow stays until the end. |

- These put a small hook into Audi's navigation program. If the Audi navigation does not
  behave as before, set `turn_box=0`, `hud_navigation=0` and `destination_flag=0` and insert
  the card again; that takes the hook out, and the CarPlay map stays.
- Tested so far: the box and the flag in an A6 C8 on P2711, the head-up display arrow in a
  Q8 on P2711, and box, arrow and flag in an S6 C8 on P2873.
- **Asian software** (new in beta 7): on `MH2p_AS_AUG35_P2873` and `MH2p_AS_AUG35_P2711` the box
  and the turn animation work with wireless CarPlay, tried in three A6 C8. The head-up display
  arrow does not come there yet.
- If you start a route in Audi's navigation while CarPlay guides, Audi's box and the head-up
  display show Audi's guidance (the head-up display new in beta 7, tried in a car on P2873).
- The flag shows once the destination is the next thing on the route. When the last turn is
  close to the destination, it is there for a few seconds only.
- **CarPlay by cable** (new in beta 8): the box, the turn animation, the call list, the
  favourites and mute now work by cable too, so far driven in an A6 C8 on P2711. If CarPlay does
  not start by cable, plug the cable in again. If that happens often, put `carplay_wired=0` into
  `settings.txt` and please report it: by cable then only the cockpit map and the calls work, as
  before.
- While the next turn is 20 km or more away, the distance shows in whole kilometres (new in
  beta 6; up to beta 5 the arrow stood there without a number).
- On other software versions all of this is off. `hud_navigation=1` shows the street name
  only there, and the box is left out.

### Calls in the cockpit

| Line in `settings.txt` | What it does |
|---|---|
| `carplay_phone=0` | Off: while CarPlay runs, the phone tab shows Audi's note again, and Audi's phone runs as built. |
| `carplay_phone_log=1` | Writes `carplay-phone.log` for a problem report (counts and lengths only, no names or numbers). |

### Two fingers on the MMI screen (new in beta 8)

| Line in `settings.txt` | What it does |
|---|---|
| `carplay_multitouch=0` | Off: CarPlay gets one finger, as Audi built it. Without the line, zoom, rotate and tilt with two fingers work in the map apps on P2711 and P2873 (from iOS 26). |

If CarPlay does not react to touches as before, set `carplay_multitouch=0`, insert the card again
and please report it. Tested in an A6 C8 on P2711 and an S6 C8 on P2873.

### Turn animation (new in beta 6)

On without any setting where the box or the head-up display's arrow is (software `P2711` and
`P2873`). From at least 300 m before a turn Audi's box shows the junction with the arrow, "in 150 m" and
a bar that empties towards the turn, much like Audi's own guidance; in between, the box is
Audi's as usual. On cars with a head-up display the junction shows there as well. It needs
Audi's own navigation on the unit; without it the animation stays off.

| Line in `settings.txt` | What it does |
|---|---|
| `turn_animation=0` | No animation, Audi's box and the arrow as before. |
| `turn_animation=500` | From at least 500 m before the turn (any number from 20 to 5000; 300 by default). |

New in beta 8: at speed the animation starts earlier, about 22 s before the turn (610 m at
100 km/h, 1500 m at most), and before exits and forks from 96 km/h on at 2.1 km. *Turn Animation
From* in the cockpit menu changes the least distance while driving.

Tested in an A6 C8 and a Q8 on P2711 (box) and in an S6 C8 on P2873 (head-up display).

### CarPlay beside the parking sensors (new in beta 6)

On without any setting, for software `P2711` and `P2873`. When Audi shows only the
parking-sensor picture on the right half of the MMI, CarPlay stays on the left and can be used.
Camera, park assist and manoeuvre assist take the whole screen as before; after switching from
the camera to the sensors, CarPlay comes back after 2 s, and after closing the camera the MMI
goes back to CarPlay instead of Audi's main menu. The sensors, their picture and the warning
tones are not touched.

| Line in `settings.txt` | What it does |
|---|---|
| `carplay_park_sensors=0` | Audi's behaviour: CarPlay makes way for the sensor picture, the main menu after the camera. |
| `park_auto_camera=1` | When the sensors come on by themselves while driving slowly, the camera opens by itself (Audi's own camera button is pressed once; the parking control unit decides). Switching back to the sensors stays until the parking display is off. Since beta 7 also the rear view in reverse gear, see below. |
| `park_reverse_view=1` | The rear view in reverse gear on its own, without the automatic camera. |

**Rear view in reverse gear** (new in beta 7): with the automatic camera on (`park_auto_camera=1`
or *Auto Park Camera* in the cockpit menu), engaging reverse gear while the camera shows the
front view presses Audi's own rear view button once. Switching back to the front view in reverse
gear stays. When you take reverse gear out, the front view comes back by itself (new in beta 8). Warning tones and the sensor popup are as before.

Tested in an A6 C8 on P2711. The rear view together with *Auto Park Camera* has only been
checked on the computer so far.

### The CarPlay picture

- **Free the map:** with `turn_box_on_map=1` the box and the iPhone's own turn card and arrival
  line say the same thing twice. `map_turn_card=0` and `map_arrival_line=0` leave the map
  alone, until you choose the turn hints in the cockpit menu: from then on the menu decides.
- **Fit the picture:** if the cockpit of your model hides part of the iPhone's cards, set
  `map_area_large` and `map_area_small` (left, top, width, height) as described in the file.
- **Pictures a second** (new in beta 8): the iPhone is asked for up to 60 instead of 30. If a map
  stutters or the MMI gets slow, `map_max_fps=30` brings the old value back.
- **Picture ends too early:** `cockpit_size=1920x722`. On an Audi Q3 the installer sets this by
  itself, no line needed.

## Feedback

Most helpful:

- Photos of the cockpit.
- The folder `Logs` from the card, above all `ClusterIntegration.log` and
  `altscreen-sessions.log`, with the turn box or the head-up display also `hud-feed.log`, for
  calls in the cockpit `carplay-phone.log` (set `carplay_phone_log=1` first).
  Please look through them before sending, the first one contains data about your MMI. The
  car copies its logs to the card whenever the card is inserted, so for a problem while
  driving insert the card once more afterwards.
- A short description: car, MMI version, phone and its software version, and what happens or
  doesn't.

If the cockpit keeps showing the Audi map for more than a few seconds after connecting even
though CarPlay is running: please let me know how long it took.

## Remove

- **Turn off only the CarPlay map:** `carplay_map=0` in `settings.txt`, then insert the card
  again, as for the install. CarPlay's turn hints in the box and on the head-up display and the
  recent calls go with the map. If the card has neither the line `carplay_map=1` nor the file
  `enable_carplay_altscreen.txt`, the installer takes the CarPlay map out as well and says so at
  the end of its log (`NOTE:`).
- **Turn off only the box, the head-up display or the flag:** `turn_box=0`, `hud_navigation=0`
  or `destination_flag=0` in `settings.txt`, then insert the card again.
- **Turn off only the calls in the cockpit:** `carplay_phone=0` in `settings.txt`, then insert
  the card again.
- **Remove everything:** create an empty file `uninstall.txt` in the folder
  `Mods/ClusterIntegration` and insert the card again. Afterwards the MMI is back to factory
  state as far as this mod is concerned. NavCompassIgnore stays installed; to remove it too,
  put an `uninstall.txt` in `Mods/NavCompassIgnore` as well (skip that if you had it before).

Free, not for sale (CC BY-NC-SA 4.0 / GPL-3.0). NavCompassIgnore and the MH2p SD ModKit are by
LawPaul (https://github.com/LawPaul), CC BY-NC-SA 4.0. The ModKit is included unchanged,
NavCompassIgnore with two changed classes (Siri).

- Download (latest version): https://github.com/CrEaK/mh2p-cluster/releases
- Bugs and questions: https://github.com/CrEaK/mh2p-cluster/issues
- Project page and tested vehicles: https://github.com/CrEaK/mh2p-cluster
