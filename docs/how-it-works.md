# How it works

A short map of the parts. The detailed record, with what was seen on which car, is in [audi-notes.md](audi-notes.md); the original project's design for the turn-by-turn bridge is in [porsche.md](porsche.md#architecture).

## The unit

The MH2p head unit runs QNX. Its user interface (the HMI) is a Java program on an old Java machine (class files at Java 1.4 level), organised in OSGi bundles. Three properties make the mod possible:

- Every jar in `/mnt/app/eso/hmi/lsd/jars/` is put in front of the HMI's own classes. A class in the mod's jar with the same name as a stock class replaces it.
- The programs that talk to the phone (`gal` for Android Auto, `dio_manager` for CarPlay) are ordinary files on a writable partition. The installer puts a small start script in their place that loads one extra library into the original program.
- The cockpit shows numbered picture sources ("displayables"). The mod's video goes to one of its own, and the HMI is asked to show that one in place of the Audi map.

Nothing in the cockpit itself is changed, and Audi's own files are only ever wrapped or shadowed, never patched in place, with one exception named below.

## Android Auto map

1. The library `gal_cluster.so` in the Android Auto receiver adds a second video sink, the instrument cluster, to what the car offers the phone.
2. The phone then sends a second H.264 stream with the map laid out for a cluster. The library copies it into shared memory.
3. The cluster daemon (`cluster`) decodes it with the unit's hardware decoder and shows it on its displayable.
4. In the HMI, `KombiMapGuard` notices that the video runs and asks the display manager to show the video in place of the Audi map, and back when it stops.

These parts are the original project's; this fork fitted the layout to the Audi cockpit.

## CarPlay map

CarPlay has the same idea under another name: a second screen stream ("altScreen") for the instrument cluster.

1. The library `altscreen.so` in `dio_manager` adds the cluster screen to what the car offers the iPhone, with its size and the areas the cockpit really shows.
2. The iPhone opens a second video stream to the car. The library accepts it on its own port, decrypts it and hands the H.264 to the same cluster daemon.
3. Audi's firewall only lets the main screen's port through, so a small watcher (`altscreen_pf.sh`) copies that rule for the second port.
4. The same guard in the HMI switches the cockpit to the video.

Around that: the steering-wheel roller's zoom steps are passed to the iPhone, the cockpit's view changes (large map, large gauges, the layouts) are passed on so the iPhone moves its cards, day and night are repeated for the cluster screen, and a checkbox in the cockpit's navigation menu switches back to the Audi map.

## Turn data, the box and the head-up display (since beta 5)

The original project sends the phone's next manoeuvre to the cockpit over BAP, the car's protocol between head unit and cluster. On the Audi units tested here the cockpit draws nothing from that alone. Audi's own turn box and the head-up display picture are drawn by the navigation program, from its own route.

- `nav/HudTurnFeed` sits between the phone integrations and the HMI's navigation service. It forwards everything and also hands the phone's manoeuvre, distance, street and arrival time to the handlers that feed the cockpit box and the head-up display.
- A small library in the navigation process (`dog.so`) makes the navigation's renderer draw its arrow scene, or the destination scene with the flag, for that manoeuvre although Audi has no route. This is the one place where a file of Audi's is changed: the navigation's `libwatchdog.so` gets one more dependency, so the library is loaded. The original is kept and put back on uninstall, byte for byte.
- The library knows the two builds of the navigation program it was written for (P2711, P2873) and does nothing on any other. If the navigation restarts several times in a row with it, it stays off.
- With CarPlay the turns come from a library in `dio_manager` (`dio_cluster.so`, the original project's CarPlay turn hook). By cable they reach it through `carplay_wired.so`, see [below](#wired-carplay-since-beta-8).
- When Audi's navigation starts its own route while the phone guides, the library lets go of its scene instead of stopping it, so Audi's route shows at once.

## Turn animation (since beta 6)

Shortly before a turn the box and the head-up display show the junction with an arrow and a bar that empties towards the turn. It is drawn by a program of its own, luka-dev's turn renderer `maneuver_render` (`src/maneuver_render/`, with a window part written for the MH2p), not by Audi's navigation.

- `nav/TurnAnimation` in the Java part, behind `HudTurnFeed`, turns the phone's manoeuvre into the renderer's packets and sends them over a local socket, from 300 m before the turn on.
- The renderer puts its own windows under the IDs of Audi's box ("20") and head-up display picture ("60"); the display manager shows the newest window of an ID. Between the turns it copies Audi's picture into them, so the box looks as before.
- So that the display manager never picks Audi's windows again, `dog.so` renames them ("A20", "A60") when the navigation creates them. The renderer still finds them under those names.
- `turn_anim.sh`, started at every boot, starts the renderer and starts it again if it ends.

## CarPlay calls in the cockpit (since beta 6)

While CarPlay runs, Audi's HMI tells the cockpit that the phone is in CarPlay mode, and the cockpit shows only a note. The phone part (`ClusterIntegration_Phone.jar`) shadows a set of Audi's phone classes:

- Towards the cockpit (BAP), each phone keeps the values it had before CarPlay, or a hands-free phone stands in if there was none, so the phone tab, the phone key and the call popup work as with Bluetooth.
- CarPlay's call state, signal and provider come from the HMI's own CarPlay interface (DSI) and are written into the models and BAP properties Audi's phone tab and popup read.
- Answering, ending and dialling go back to CarPlay through the same interface; dialling uses Audi's own way to hand a `tel:` link to the iPhone.
- A library in `dio_manager`, `carplay_phone.so` (`src/carplay_phone/`), reads the recent calls and favourites and the mute state from CarPlay's own messages to the car and hands them to the Java part through files in `/tmp`.

## Wired CarPlay (since beta 8)

The three libraries above that read CarPlay's messages (turns, calls, EV routing) hang on Audi's own iAP2 library, which carries them over the wireless connection. With a cable `dio_manager` runs iAP2 through another library, the Cinemo SDK, so on their own those three see nothing: the map and the calls would work by cable, the turn in the box, the call lists and mute would not.

`carplay_wired.so` (`src/carplay_wired/`) reads the wired messages at Cinemo's transport and hands them to the same three libraries, as if they had come the wireless way; what they add goes back into the packet on its way to the iPhone. Nothing is written twice and the Java part does not change. It is on by default on P2711 and P2873 with the CarPlay map; `carplay_wired=0` in `settings.txt` leaves it out, `2` only reads along and logs.

## Two fingers for CarPlay on the MMI screen

The MMI's touch screen, the HMI and `dio_manager` all pass every finger on. What cuts them down to one is a setting of `dio_manager` (`screen.fingers`, 1 in Audi's configuration): it decides the touch screen the iPhone is told when CarPlay connects (a HID descriptor) and the size of every touch report. Raising it would not help, because the multi-finger form built into Audi's AirPlay library gives the fingers no numbers, and the iPhone then takes them for one finger that jumps.

A library in `dio_manager`, `multitouch.so` (`src/multitouch/`), takes over the two functions that build the descriptor and the reports. It tells the iPhone a touch screen with two fingers, each with its number, and keeps every finger in its place for as long as it is down. `carplay_multitouch=0` in `settings.txt` leaves it out.

## CarPlay beside the parking sensors (since beta 6)

Audi's HMI takes the whole screen from the phone for every parking display, the sensor popup on the right half included. The parking part (`ClusterIntegration_ParkSensors.jar`) shadows the one class that decides this: for the sensors alone CarPlay keeps the screen, the camera and park assist take it as before, and afterwards the HMI returns to CarPlay instead of Audi's main menu. As an option it presses Audi's camera button in the popup itself when the sensors come on.

## The Java files

The Java part is split into jars so that each feature can be removed alone: `ClusterIntegration_Navigation.jar` (map, zoom, box, head-up display, animation), `ClusterIntegration_Phone.jar` (calls) and `ClusterIntegration_ParkSensors.jar` (parking), plus a small stand-in for a Porsche class the Audi image lacks.

## Installing and removing

LawPaul's SD ModKit is a signed update the unit accepts from a card; it runs the mod's `Update/install.sh` and, at every boot, `Persist/install.sh`. The installer backs up every file it touches to `Update/Backup` on the card and lists it in `manifest.txt`; `uninstall.sh` restores from that. The unit's tool set is small (no `cmp`, no `grep -a`, an old shell), which is why the installer is written the way it is and why [the tests](development.md) run it under three simulated tool sets.
