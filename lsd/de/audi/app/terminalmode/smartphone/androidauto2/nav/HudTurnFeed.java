/*
 * HudTurnFeed - trial: the phone's next turn on the head-up display.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Off unless the installer wrote /mnt/app/eso/bin/apps/cluster/hud_feed (from
 * Mods/ClusterIntegration/hud_arrows.txt): without that file wrap() hands the
 * service back untouched and nothing here runs.
 *
 * Why this way. On a cockpit coded for the map the turn arrows are not sent
 * over BAP (see the README, "CarPlay on Audi"). The head-up display gets its
 * picture from another place: Audi's navigation hands a pair of
 * org.dsi.ifc.komoview.RouteInfoElement to
 * de.audi.tghu.navi.app.cluster.MOSTHUDKDKHandler.setRouteInfo(), which passes
 * it to the DSIKOMOView service (instance HUD) that draws the manoeuvre
 * (NaviClusterCommonExtension.updateKOMOFollowInfo() in the stock code, read
 * in the P2711 and P2873 images). The handler only exists when the car is
 * coded for it (UtilFrameworkAccess.hasMOSTHUD). The manoeuvre element uses
 * the BAP numbering (TURN = 13 ...) and the BAP direction, which is what the
 * Android Auto and CarPlay integrations already compute for
 * CombiBAPServiceNavi.
 *
 * The head-up display has a second, text path: the same stock class feeds a
 * KOMOCaller of its own (getKomoCallerHUD(), DSIKOMONavInfo instance HUD) with
 * setDistanceToNextManeuver(value, unit, valid) and setTurnToStreet(street, "")
 * next to setCurrentStreet. The first trial (hud2, an Audi on P2711 with
 * wireless CarPlay, 2026-11-26) fed only the element pair: the handler took 73
 * pairs without an error and the display kept showing the current street. So
 * this version also feeds the text path, takes the first element of the pair
 * from the navigation's own followInfoRIE as the stock code does, hands the
 * display back through updateKOMOFollowInfo() when the phone's guidance ends,
 * and a watcher thread writes down what the navigation itself puts into the
 * handler and the caller (the reference for a drive with Audi's own guidance)
 * and sends ours again when the navigation replaced it.
 *
 * So this class sits between those integrations and CombiBAPServiceNavi as a
 * java.lang.reflect.Proxy: every call is forwarded unchanged, and
 * updateRGStatus / updateManeuverDescriptor / updateDistanceToNextManeuver /
 * updateTurnToInfo are also turned into the element pair for the HUD handler.
 * The handler is reached from the navigation's CombiBAPListener, which the
 * mod's CombiBAPServiceNaviListenerWrapper sees when the navigation registers
 * it. Everything is reflection inside catch-alls; one line per change goes to
 * hud-feed.log in the ModKit log folder (copied to the card by the next
 * ModKit run), so a car without a head-up display handler says so there.
 *
 * With the hook in navStartup (below) a head-up display showed an arrow for the first time on 2026-11-27,
 * on its style 5 (hudSetting 2: follow_hud.svg, arrow and distance); it did not follow the manoeuvres yet,
 * see "The freeze".
 *
 * The cockpit's box (trial komo1, marker cluster/komo_feed). The picture the
 * cockpit shows at the right while Audi's navigation guides comes from the same
 * renderer (navStartup, KomoViewService, instance cluster): the "follow" scene
 * is assets/olympia/.../294x320/follow/follow.svg with the destination from the
 * first element of the pair (%FLAG% %ETA% %DTD%) and the next manoeuvre from
 * the second (%ARROW% %D_PREFIX% %DTNM%). For the cockpit the stock code sends
 * the pair through KOMOService -> KOMOCaller -> DSIKOMOView.setRouteInfo(). With
 * the marker, KOMOCaller.komoView of the cockpit is replaced by a proxy that
 * forwards every call and, while the phone guides, swaps the second element for
 * the phone's manoeuvre; a change at the phone is sent with the navigation's
 * last first element. The scene itself is switched by Audi's own guidance, so
 * this shows something only while an Audi route runs as well. The proxy takes
 * no lock of this class (it is called inside KOMOCaller's monitor).
 *
 * Showing the box without an Audi route (trial komo2, marker cluster/komo_show).
 * The cockpit shows the box when ClusterKDKHandlerFPK publishes "KDK visible"
 * (hint 4 in the HMI models 168 and 4652), which refreshState() does when the
 * renderer is enabled, the navigation guides (updateRgActive) and the renderer
 * reported a picture (DSIKOMOView attribute visibility -> updateKOMOViewVisible).
 * The renderer reports a picture only for a scene other than its empty one
 * (on_rendered: "EmptyScene" freezes it and sets the frame invisible), and its
 * scenes follow Audi's own guidance. With the marker, while the phone guides and
 * Audi does not, both inputs of the handler are set by hand, to see whether the
 * cockpit then makes room for the box. What the box holds then is the renderer's
 * empty picture: this trial is about the room, not the content.
 *
 * The content (trial navhook1/komo3). src/navhook/komo_hook.c, preloaded into
 * navStartup, switches the renderer to its "follow" scene when the first byte
 * of /tmp/komo_follow is '1'. This class keeps that file while komo_show is
 * set: '1' while the phone guides and Audi does not, '0' while both guide (the
 * scenes are Audi's), no file otherwise. The hook looks at the file on every
 * setRouteInfo, so the file is written before the pair goes out, and a change
 * of the file alone is followed by sending the current pair once more.
 *
 * With the hook in navStartup (switch cluster/komo_hook) the renderer reports its
 * picture itself, so only "guidance runs" is set by hand. Setting and clearing
 * "has a picture" by hand as well left the handler and the renderer apart after a
 * CarPlay route: the Audi box then stayed away until the next MMI start (A6 C8,
 * 2026-11-27). The watcher writes the handler's inputs to the log when they change.
 *
 * The freeze (komo8). On 2026-11-27 the box of an A6 stopped following a few seconds after a second route
 * had started, and on a car with a head-up display the arrow there stayed at the phone's first data. The
 * cause is in the hook's first version (see src/navhook/komo_hook.c): the render engine went to sleep under
 * the follow scene. The hook now wakes it inside setRouteInfo, and the watcher sends the current pair every
 * few seconds while the phone guides, so that a parked car gets such a call as well.
 *
 * The phone goes away (komo13). CarPlay's turn hook writes its state only when the phone sends something, so
 * a session that ends leaves the last route standing and the box up. phoneWatch() takes everything back when
 * the map hook's session file goes (or, with an older map hook, the phone's cockpit video) while CarPlay
 * guides, and goes on when the phone speaks again. Not seen on a car yet.
 *
 * The cockpit's tab (komo11, komo12). cockpit() writes down what the cockpit tells the navigation about its
 * display, and the handler's line carries its layout fields. On an A6 (2026-11-28) a change of the tab away
 * from the map and back showed as IMapClusterService.switchKombiMapToHiddenContext / ...ToAShownContext; the
 * BAP indication setMapVisibility did not come, and the view size showed only in the handler's "big stage".
 * The cockpit kept the box in every tab. With the switch cluster/komo_tab (trial) the box is taken away while
 * the cockpit shows the map and that map is the phone's (/tmp/altscreen_video), and comes back in the other
 * tabs. Seen on an A6 with CarPlay on 2026-11-28.
 *
 * Android Auto (komo14). The box, the flag and the end of a route ran with Android Auto on an A6 on
 * 2026-11-28 as they are. Two things did not fit: the arrival line (Android Auto has none, see tap()) and
 * komo_tab, which knew the phone's map by CarPlay's file only; KombiMapGuard now says when Android Auto's map
 * has the cockpit (aaMap()). Not seen on a car yet.
 *
 * One wish per view (komo10). The hook (navhook6) tells the head-up display's view from the cockpit's by its
 * style variant and reads two bytes from the follow flag file, the cockpit's and the head-up display's. The
 * cockpit's is set with komo_show, the head-up display's with hud_feed and komo_hook, so the arrow on the
 * head-up display works without the box in the cockpit and the other way round. Both together write the one
 * byte of before. Not seen on a car yet.
 *
 * The flag at the destination (komo9, trial, switch cluster/komo_dest). Audi's own guidance changes from
 * the arrow to a picture with a flag near the destination. That picture is a scene of its own in the renderer
 * (type 5, "destination"), a fixed image that needs nothing from Audi's route. With the switch, the follow
 * flag file holds '5' in place of '1' once the phone's next manoeuvre is the arrival (element 3) and 200 m
 * away or nearer; the hook (navhook5) then shows that scene. Without the switch nothing changes. An older
 * hook reads '5' as "hands off", so the switch belongs to navhook5 only. Not seen on a car yet.
 *
 * Arrival and remaining distance (komo5). The upper half of the box comes from the
 * first element: etaHours / etaMinutes / etaTimeFormat and distance / distanceFormat /
 * distanceUnit (Audi's own on the car: {distance=48, distanceFormat=1, etaHours=18,
 * etaMinutes=10, decimalMark=",", distanceUnit="km"}). The phone integrations give
 * the remaining seconds (updateTimeToDestination) and metres
 * (updateDistanceToDestination). The arrival is the car's local time
 * (ISysServices.clock().localTime(), reached through the extension's navigationEnv)
 * plus the remaining seconds, read as the stock code reads its arrival time
 * (KOMOService.convertTimeToKOMO: Date and GregorianCalendar, here in GMT because the
 * value is local time already). What the clock gave is written to the log once.
 *
 * Audi guides as well (komo27). While Audi's own navigation guides (rgActive of the extension), box and
 * head-up display are its own, as the hook's scene already was (navhook8, "hands off"): no phone pair to the
 * cockpit's view or the HUD handler, no turn animation. tester-02 (S6, P2873, Beta 6, 2026-12-08) started
 * one navigation while the other guided: the phone's end took the HUD handler's guidance away
 * (updateRgActive(false)) while Audi still guided, and the head-up display stayed empty until a route
 * started anew; while both guided the box showed the phone's arrival and arrow without a distance. Now the
 * phone's end only gives the navigation its pair back (updateKOMOFollowInfo) and its distance and street
 * (refreshDistanceToNextManeuver); the watcher notices Audi starting or stopping within a round and sends
 * the phone's turn again once Audi stopped. Not seen on a car yet.
 *
 * Android Auto's arrival (komo25). Android Auto's legacy turn messages carry no arrival, so the box showed
 * none (komo14; on the car "0:00", Issue 21). aa_navprobe.so in gal (navprobe5) lets the phone send its
 * modern navigation messages and writes the first destination's arrival to /tmp/aa_eta once a second
 * ("eta=21:54 seconds=1030 meters=14552 display=15 unit=2"; A6 with a Pixel 7, 2026-12-07). The watcher
 * reads that file while Android Auto guides and takes its seconds and metres as the CarPlay integration's
 * updateTimeToDestination / updateDistanceToDestination are taken: the arrival is worked out from the car's
 * clock as for CarPlay. A file that has not changed for AA_ETA_FRESH_MS counts as gone. Without the file
 * nothing changes. komo26: "not changed for" is measured on Java's clock between two looks at the file, never
 * as the file's time against Java's time: on the A6 the file said 1 January (the unit's own clock, the
 * HMI's time comes from elsewhere) and komo25 took every file for stale and showed nothing (2026-12-08).
 * komo28: komo26 (Android Auto's arrival) and komo27 (Audi guides as well) in one build, and the watcher
 * lets TurnBoxSetting keep /tmp/aa_turncard_hidden in step with "Map: Audi" (Google's turn card, aanav5).
 * komo29: without a distance the box's turn element carries no "in": tester-02 saw an "in" alone blink with
 * Google Maps over CarPlay (S6, 2026-12-10), which sent no distance for two minutes after its start and
 * each new manoeuvre's distance up to 0.8 s after its arrow.
 *
 * Java 1.4 source level.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import de.audi.atip.interapp.combi.bap.navi.data.CombiBAPNaviManeuverDescriptor;
import de.audi.atip.interapp.combi.bap.navi.data.DistanceUnit;
import de.audi.tghu.navi.app.osgi.wrapper.CombiBAPServiceNaviListenerWrapper;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.lang.reflect.Proxy;
import java.util.Calendar;
import java.util.Date;
import java.util.GregorianCalendar;
import java.util.Hashtable;
import java.util.TimeZone;
import java.util.Vector;

import org.dsi.ifc.komoview.ManeuverElement;
import org.dsi.ifc.komoview.RouteInfoElement;
import org.dsi.ifc.komoview.TrafficInfo;

public final class HudTurnFeed implements InvocationHandler, Runnable {
    private static final String MARKER = "/mnt/app/eso/bin/apps/cluster/hud_feed";
    private static final String LOG_DIR = "/mnt/ota/modkit/Logs";
    private static final String LOG_MAIN = LOG_DIR + "/hud-feed.log";
    private static final String LOG_TMP = "/tmp/hud-feed.log";
    /** Written by the hook in the navigation process (src/navhook/komo_hook.c). */
    private static final String HOOK_LOG = "/tmp/komo_hook.log";
    private static long hookLogAt;
    private static volatile int viewCalls;
    private static final long LOG_LIMIT = 256L * 1024L;
    private static final String KOMO_MARKER = "/mnt/app/eso/bin/apps/cluster/komo_feed";
    private static final String SHOW_MARKER = "/mnt/app/eso/bin/apps/cluster/komo_show";
    private static final String FOLLOW_FLAG = "/tmp/komo_follow";
    private static final String HOOK_SWITCH = "/mnt/app/eso/bin/apps/cluster/komo_hook";
    private static final String BUILD = "komo34";
    /* the dio_manager hook keeps this file from a CarPlay session's start to its end (altscreen.so "ui2" and later) */
    private static final String PHONE_SESSION = "/tmp/altscreen_session";
    private static boolean sessionSeen, sessionEver, videoSeen;
    /* the phone went away while it guided: our output is taken back until it says something again */
    private static boolean phoneGone;
    private static String lastSource = "";
    /* trial: the box in the cockpit only while the cockpit does not show the map (the phone's map draws its own turn card) */
    private static final String TAB_SWITCH = "/mnt/app/eso/bin/apps/cluster/komo_tab";
    /* the dio_manager hook keeps this file while the phone's map runs on the cockpit */
    private static final String PHONE_MAP = "/tmp/altscreen_video";
    private static final Object WAKE = new Object();
    private static boolean woken;
    private static boolean tabHidden;
    /* trial: near the end of the phone's route the hook shows the renderer's destination scene (the flag) */
    private static final String DEST_SWITCH = "/mnt/app/eso/bin/apps/cluster/komo_dest";
    /* EManeuverElement DESTINATION, as the phone integrations send the arrival */
    private static final int ELEMENT_DESTINATION = 3;
    private static final int DEST_METERS = 200;
    private static boolean destScene;
    /* the phone gave a distance after the manoeuvre last changed: the one before belongs to the turn just passed */
    private static boolean distFresh;
    /*
     * Roundabout hold. At a roundabout with its third exit the phone moved on to the next turn at the
     * entry ("10 m"), and the head-up display showed that turn while the driver was still looking for the
     * exit (Alex1907, Q8, CarPlay, 2026-12-06; at two roundabouts before it the phone said "leave the
     * roundabout" first and moved on 5 to 7 s later). So when the phone leaves a roundabout manoeuvre for
     * another one at 30 m or nearer, box, head-up display and turn animation keep the roundabout for the
     * time the way round takes, guessed from the exit's direction (right-hand traffic: 90 degrees of arc
     * for a right exit, 180 straight on, 270 for a left one; 3.5 s per 90 degrees, 4 to 12 s). It ends at
     * once when the next turn is 150 m or nearer, the phone says "leave the roundabout", or the guidance
     * ends. The file HOLD_OFF switches it off. kreisel3 (komo30): komo24 held 3 s per 90 degrees, 4 to 10 s,
     * and on Alex1907's drives (2026-12-11, seven roundabouts, every one left by the phone 10 m before the
     * entry and every hold ended by the time) straight on took some 8 to 10 s where 6 s were held, so
     * kreisel3 held 4.5 s per 90 degrees, 5 to 15 s. kreisel4: on tester-02's S6 (P2873, dev9, 2026-12-13,
     * six roundabouts, five holds ended by the time) the roundabout stayed 3 to 4 s after the exit with
     * 9 s straight on; 3.5 s per 90 degrees, 4 to 12 s is between the two cars (7 s straight on).
     */
    private static final String HOLD_OFF = "/mnt/app/eso/bin/apps/cluster/roundabout_nohold";
    /*
     * bapgate1: while Audi's own navigation guides, the phone's integration sends nothing to the cluster over BAP.
     * The shipped CarPlayClusterIntegration ends the phone's guidance with updateRGStatus(0), empty lanes and
     * manoeuvre state 1 (doStopRouteGuidance), AndroidAutoClusterIntegration likewise (doClearCluster), without
     * asking whether Audi's navigation guides. Audi's navigation tells the cluster of its own guidance over the same
     * CombiBAPServiceNavi only when it starts. When Audi's navigation was started while the phone guided, iOS ended
     * the phone's guidance 0.1 to 1 s later, the integration's "guidance off" came after Audi's "on", and cluster and
     * head-up display fell back to their layout without navigation (FranzMaier, S6, P2873, dev29, 2026-12-18: photo
     * of the head-up display with speed limit and speed back in the middle, Audi's box arrow then gone; Audi's route
     * stopped and started by hand brought both back). Calls are still remembered: when Audi's navigation stops while
     * the phone guides, the last call of each kind goes to the cluster again. This file turns the gate off.
     */
    private static final String BAP_GATE_OFF = "/mnt/app/eso/bin/apps/cluster/bap_gate_off";
    private static final Vector BAP_FEEDS = new Vector();   /* the feeds in front of an integration's BAP service */
    private static final int HOLD_AT_METERS = 30;
    private static final int HOLD_NEAR_METERS = 150;
    private static final long HOLD_MS_PER_QUARTER = 3500L;
    private static final long HOLD_MIN_MS = 4000L;
    private static final long HOLD_MAX_MS = 12000L;
    private static long holdUntil;
    private static int holds;
    private static final long WATCH_MS = 2000L;
    /* komo31: a watcher round this much later than WATCH_MS is logged, at most LATE_LINES times per start */
    private static final long LATE_MS = 3000L;
    private static final int LATE_LINES = 20;
    /* aa_navprobe.so (gal) writes Android Auto's arrival here, see komo25 above */
    private static final String AA_ETA = "/tmp/aa_eta";
    private static final long AA_ETA_FRESH_MS = 15000L;
    private static long aaEtaStamp = -1L;
    private static long aaEtaSize = -1L;
    private static long aaEtaChangedAt;     /* Java's clock when the file last changed */
    private static boolean aaEtaUsed;
    private static boolean aaEtaNoted;      /* the first sight of the file is written down once */
    /* while the hook shows the follow scene: the current pair once more every so many watcher rounds */
    private static final int BEAT_ROUNDS = 2;
    private static int beat;
    /* what the cockpit last said about its map area, one text per kind (see cockpit()) */
    private static final Object COCKPIT = new Object();
    private static final String[] cockpitLast = new String[8];
    private static int cockpitLines;
    /**
     * The cockpit shows the map in its centre (the navigation's map context, see mapContext()). False until the
     * cockpit says "shown" (komo18): on an A6 the first word after a start was "shown" in 35 of 46 starts, within
     * 45 s in 32 of them, never "hidden", and 11 starts had no word at all. A cockpit that starts in another tab
     * says nothing, so "true until told otherwise" kept the box away there until the tab was changed twice
     * (A6, 2026-11-29: route started at 57 s in another tab, the box came at 66 s after map and back).
     */
    public static volatile boolean mapShown = false;
    /* Android Auto's map is what the cockpit's map area shows (KombiMapGuard) */
    private static volatile boolean aaMapShown;
    /* whether the next tick() sends to the cockpit's view as well */
    private static boolean tickBox = true;
    /* the navigation's own data: a line when it changes in kind, distance steps at most this often */
    private static final long QUIET_MS = 10000L;

    /* DSIKOMOView.ROUTEINFOELEMENTTYPE_RIE_MANEUVER; EManeuverElementEelement.SIDE_STREET */
    private static final int RIE_MANEUVER = 3;
    private static final int ELEMENT_SIDE_STREET = 128;

    private static final Object LOCK = new Object();

    /* the phone's guidance as last sent to CombiBAPServiceNavi (one phone at a time) */
    private static int rgStatus;
    private static int mainElement = -1;
    private static int direction;
    private static byte[] sideStreets;
    private static int distValue = -1;      /* BAP: tenths of the unit */
    private static int distUnit;
    private static int passedValue = -1;    /* the distance taken back at a manoeuvre change; -1 = none */
    private static int passedUnit;
    private static boolean passedRepeatSaid;
    private static boolean bargraphOn;
    /*
     * Far turns (see farDistance()): the integrations send no distance from 20 km on, so their subclasses hand
     * the phone's metres over here. distCalls counts the distance calls that reached the proxy; tapValue/tapUnit
     * is the last of them, which the integration's heartbeat keeps repeating while the turn is far.
     */
    private static final int FAR_METERS = 20000;
    private static volatile int distCalls;
    private static volatile boolean fed;
    private static int tapValue = -1;
    private static int tapUnit = -1;
    private static boolean farOn;
    private static int farStaleValue = -1;
    private static int farStaleUnit;
    private static long noNumberSince;
    private static String noNumberWhy = "";
    private static int noNumberLines;
    private static long destSec = -1L;      /* remaining seconds to the destination */
    private static int destMeters = -1;
    private static int destUnit;            /* BAP unit the phone wants: 0 metric, 4 miles */
    private static String road = "";
    private static String signPost = "";

    private static Object handler;
    private static Object ext;              /* NaviClusterCommonExtension */
    private static Object hudCaller;        /* its KOMOCaller for the HUD text path */
    private static long offAt;              /* hudaus2: when the cockpit menu switched the display off, 0 = not */
    private static int offLines;            /* hudaus2: looks written since then (offLook) */
    private static boolean holdRg;          /* hudaus2: send() leaves the handler's guidance flag alone */
    private static Object rgLater;          /* hudaus2: handler whose guidance flag goes off a round later */
    private static final long RG_LATER_MS = 800L;
    private static Object styleHandler;     /* hudaus3: the HUD handler whose view style was set to 255 */
    private static Object ourPair;          /* the array we handed to the handler last */
    private static int keptLines;           /* komo33: lines about the phone's pair left in the handler */
    private static boolean textSent;
    private static long textValue = -1L;
    private static int textUnit = 255;
    private static boolean textValid;
    private static String textRoad = "";
    private static boolean watching;
    private static long replaced;
    private static long textReplaced;
    private static String lastFirst = "";
    private static String lastSecond = "";
    private static final Object REC = new Object();
    private static final String[] recShape = new String[3];
    private static final String[] recFull = new String[3];
    private static final long[] recTime = new long[3];

    /* the cockpit's box; the volatile ones are read by the view proxy without LOCK */
    private static volatile Object clusterView;                 /* the real DSIKOMOView of the cockpit */
    private static volatile Object clusterProxy;                /* what KOMOCaller.komoView holds now */
    private static volatile RouteInfoElement clusterTurn;       /* the phone's manoeuvre while it guides */
    private static volatile RouteInfoElement[] audiPair;        /* what the navigation sent last */
    private static volatile String audiPrefix;
    private static volatile String audiDecimal;
    private static volatile String ownDecimal;                  /* the HMI's decimal mark, from Audi's formatter */
    /* the phone's destination for the first element: hour, minute, time format (2 = none), distance, distance format */
    private static volatile int[] destInfo;
    private static volatile String destUnitText;
    private static String lastDest = "";
    private static int clockLogged;         /* 0 nothing yet, 1 logged without a time, 2 logged with one */
    private static Object clusterCaller;
    private static boolean clusterSent;
    private static long clusterPushes;
    private static volatile long swapped;
    private static String lastBox = "";
    private static boolean kdkForced;
    private static boolean kdkForcedVisible;    /* we set "the renderer has a picture" by hand */
    private static String lastKdkWatch = "";
    private static long kdkAsserts;
    private static String lastKdk = "";
    private static int followState = -2;    /* what FOLLOW_FLAG stands for: -2 unknown, -1 no file, 0 hands off, else scene * 100 + 10 (cockpit) + 1 (head-up display) */
    private static String lastNote = "";
    private static String lastState = "";
    private static String lastPush = "";
    private static boolean sentActive;
    /* Audi's own navigation guided at the last push(): box and head-up display were left to it (komo27) */
    private static boolean audiGuided;
    private static long pushes;

    private final Object target;
    private final String source;
    private final boolean view;             /* proxy in front of the cockpit's DSIKOMOView */
    private final Hashtable bapLast = new Hashtable();  /* bapgate1: "name/args" -> { Method, Object[] } of the last call */
    private final Vector bapOrder = new Vector();       /* bapgate1: those keys in the order first seen */
    private boolean bapHeld;                            /* bapgate1: calls are being held back now */
    private int bapHeldCalls;

    private HudTurnFeed(Object target, String source) {
        this(target, source, false);
    }

    private HudTurnFeed(Object target, String source, boolean view) {
        this.target = target;
        this.source = source;
        this.view = view;
    }

    /**
     * Returns the service itself, or with the marker installed a proxy that
     * forwards to it and feeds the head-up display. Never throws.
     */
    public static Object wrap(Object service, String source) {
        if (service == null) {
            return null;
        }
        try {
            if (!new File(MARKER).exists() && !new File(KOMO_MARKER).exists() && !new File(SHOW_MARKER).exists()
                    && !TurnAnimation.on()) {
                return service;
            }
            Class ifc = Class.forName("de.audi.atip.interapp.combi.bap.navi.CombiBAPServiceNavi");
            if (!ifc.isInstance(service)) {
                log("wrap " + source + ": " + service.getClass().getName() + " is not a CombiBAPServiceNavi, left alone");
                return service;
            }
            HudTurnFeed feed = new HudTurnFeed(service, source);
            Object proxy = Proxy.newProxyInstance(ifc.getClassLoader(), new Class[] { ifc }, feed);
            BAP_FEEDS.addElement(feed);
            fed = true;
            log("wrap " + source + ": feeding from " + service.getClass().getName() + ", level " + readLevel()
                    + ", cockpit box " + (komoOn() ? "on" : "off") + ", shown without an Audi route "
                    + (showOn() ? "on" : "off") + " (" + BUILD + ")");
            startWatch();
            TurnAnimation.start();
            return proxy;
        } catch (Throwable t) {
            log("wrap " + source + " failed, service left alone: " + t);
            return service;
        }
    }

    public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
        Object result;
        if (this.view) {
            Object[] a = args;
            try {
                a = viewArgs(method.getName(), args);
            } catch (Throwable t) {
                a = args;
                note("cockpit box: " + method.getName() + " passed on unchanged: " + t);
            }
            try {
                return method.invoke(this.target, a);
            } catch (InvocationTargetException e) {
                throw e.getTargetException();
            }
        }
        if (this.bapHold(method, args)) {
            result = null;
        } else {
            try {
                result = method.invoke(this.target, args);
            } catch (InvocationTargetException e) {
                throw e.getTargetException();
            }
        }
        try {
            this.tap(method.getName(), args);
        } catch (Throwable t) {
            note("tap " + method.getName() + " failed: " + t);
        }
        return result;
    }

    /*
     * bapgate1: true when the call is not to reach the cluster (Audi's navigation guides). Only the void update...
     * calls of CombiBAPServiceNavi are held; the last call of each kind is remembered either way.
     */
    private boolean bapHold(Method method, Object[] args) {
        String name = method.getName();
        if (!name.startsWith("update") || method.getReturnType() != Void.TYPE) {
            return false;
        }
        String key = name + "/" + (args != null ? args.length : 0);
        synchronized (this.bapLast) {
            if (this.bapLast.put(key, new Object[] { method, args }) == null) {
                this.bapOrder.addElement(key);
            }
        }
        boolean audi;
        try {
            audi = !new File(BAP_GATE_OFF).exists() && truth(findExt(), "rgActive");
        } catch (Throwable t) {
            audi = false;
        }
        if (!audi) {
            if (this.bapHeld) {
                this.bapHeld = false;
                log("BAP: Audi's navigation does not guide, " + this.source + " reaches the cluster again ("
                        + this.bapHeldCalls + " calls held back, now " + name + ")");
            }
            return false;
        }
        if (!this.bapHeld) {
            this.bapHeld = true;
            this.bapHeldCalls = 0;
            log("BAP: Audi's navigation guides, " + this.source + "'s calls to the cluster are held back while it does"
                    + " (first " + name + (args != null && args.length == 1 ? " " + args[0] : "") + ")");
        }
        this.bapHeldCalls++;
        return true;
    }

    /* bapgate1: Audi's navigation stopped while the phone guides: the phone's last calls go to the cluster again. */
    private static void bapReplay(String why) {
        for (int i = 0; i < BAP_FEEDS.size(); i++) {
            HudTurnFeed f = (HudTurnFeed) BAP_FEEDS.elementAt(i);
            Object[] rg = (Object[]) f.bapLast.get("updateRGStatus/1");
            Object[] rgArgs = rg != null ? (Object[]) rg[1] : null;
            if (rgArgs == null || !(rgArgs[0] instanceof Integer) || ((Integer) rgArgs[0]).intValue() != 1) {
                continue;                   /* this integration's phone does not guide */
            }
            int sent = 0;
            String failed = "";
            Vector keys;
            synchronized (f.bapLast) {
                keys = (Vector) f.bapOrder.clone();
            }
            for (int k = 0; k < keys.size(); k++) {
                Object[] call = (Object[]) f.bapLast.get(keys.elementAt(k));
                if (call == null) {
                    continue;
                }
                try {
                    ((Method) call[0]).invoke(f.target, (Object[]) call[1]);
                    sent++;
                } catch (Throwable t) {
                    failed = failed + " " + keys.elementAt(k) + ": " + t;
                }
            }
            f.bapHeld = false;
            log("BAP: " + f.source + "'s last calls sent to the cluster again (" + sent + " of " + keys.size() + ", "
                    + why + ")" + (failed.length() > 0 ? "; failed:" + failed : ""));
        }
    }

    private void tap(String name, Object[] a) {
        if (a == null) {
            return;
        }
        synchronized (LOCK) {
            boolean changed = false;
            boolean ended = false;
            boolean back = false;
            if ("updateRGStatus".equals(name) && a.length == 1) {
                int v = ((Integer) a[0]).intValue();
                if (phoneGone) {
                    /* the first word after the phone was gone is about a new route: nothing of the old one counts */
                    phoneGone = false;
                    forgetRoute();
                    log("the phone is back (" + this.source + " " + name + " " + v + ")");
                }
                changed = v != rgStatus;
                ended = rgStatus == 1 && v != 1;
                rgStatus = v;
            } else if ("updateManeuverDescriptor".equals(name) && a.length == 1) {
                Object[] list = (Object[]) a[0];
                CombiBAPNaviManeuverDescriptor d = list != null && list.length > 0
                        ? (CombiBAPNaviManeuverDescriptor) list[0] : null;
                int element = d != null ? d.mainElement : -1;
                int dir = d != null ? d.direction : 0;
                byte[] side = d != null ? d.sideStreets : null;
                boolean other = element != mainElement || dir != direction;
                changed = other || !same(side, sideStreets);
                if (other) {
                    maybeHold("another manoeuvre", element);
                    passedDistance("another manoeuvre");
                }
                if (element != mainElement) {
                    distFresh = false;
                }
                mainElement = element;
                direction = dir;
                sideStreets = side;
            } else if ("updateDistanceToNextManeuver".equals(name) && a.length == 4) {
                int value = ((Integer) a[0]).intValue();
                int unit = ((Integer) a[1]).intValue();
                boolean bar = ((Boolean) a[2]).booleanValue();
                distCalls++;
                tapValue = value;
                tapUnit = unit;
                if (farOn && value == farStaleValue && unit == farStaleUnit) {
                    /* the heartbeat's repeat of the integration's last value while the turn is 20 km or more away */
                    return;
                }
                farOn = false;
                if (passedValue >= 0 && value == passedValue && unit == passedUnit) {
                    /* the heartbeat's repeat of the manoeuvre before, see passedDistance() */
                    if (!passedRepeatSaid) {
                        passedRepeatSaid = true;
                        log("the phone repeats the last manoeuvre's distance (" + value + " unit " + unit
                                + "): not shown for this one");
                    }
                    return;
                }
                passedValue = -1;
                changed = value != distValue || unit != distUnit || bar != bargraphOn;
                distFresh = true;
                distValue = value;
                distUnit = unit;
                bargraphOn = bar;
            } else if (("updateTimeToDestination".equals(name) || "updateDistanceToDestination".equals(name))
                    && a.length == 3 && "AndroidAuto".equals(this.source)) {
                /*
                 * Android Auto has no arrival: its integration hands on the distance to the next turn as
                 * "distance to the destination" and that distance / 13 m/s as the time. In the box that was
                 * "arrival now, 20 m" next to Google's own "18 min, 15 km" (A6, 2026-11-28). Not taken; the
                 * box's upper half then shows the flag without a time.
                 */
                return;
            } else if ("updateTimeToDestination".equals(name) && a.length == 3) {
                long sec = ((Long) a[2]).longValue();
                changed = sec != destSec;
                destSec = sec;
            } else if ("updateDistanceToDestination".equals(name) && a.length == 3) {
                int m = ((Integer) a[0]).intValue();
                int u = a[1] != null ? ((DistanceUnit) a[1]).value() : 0;
                changed = m != destMeters || u != destUnit;
                destMeters = m;
                destUnit = u;
            } else if ("updateTurnToInfo".equals(name) && a.length == 2) {
                String r = a[0] != null ? (String) a[0] : "";
                String s = a[1] != null ? (String) a[1] : "";
                changed = !r.equals(road) || !s.equals(signPost);
                if (!r.equals(road) && road.length() > 0) {
                    /* two manoeuvres with the same arrow in a row: the road is all that tells them apart */
                    maybeHold("another road to turn into", mainElement);
                    passedDistance("another road to turn into");
                }
                road = r;
                signPost = s;
            } else {
                return;
            }
            lastSource = this.source;
            if (phoneGone) {
                /* data flows, so the phone is there after all (its video ended, not its session): go on where it was */
                phoneGone = false;
                rgStatus = 1;
                back = true;
                log("the phone is back (" + this.source + " " + name + "), its guidance goes on");
            }
            if (changed || back) {
                push(this.source + " " + name);
            }
            if (ended) {
                forgetRoute();
            }
        }
    }

    /*
     * LOCK held, from the watcher. CarPlay's turn hook never says that the phone is gone: its state keeps the
     * last route, and the box stayed up after CarPlay was switched off in the MMI (A6, 2026-11-28). The map
     * hook in the same process keeps a file for the length of the session; where an older one does not, the
     * end of the phone's cockpit video stands in. When that goes while CarPlay guides, everything of ours is
     * taken back as at the end of a route; the route's data stays until the phone says something again.
     */
    private static void phoneWatch() {
        boolean session = false;
        boolean video = false;
        try {
            session = new File(PHONE_SESSION).exists();
            video = new File(PHONE_MAP).exists();
        } catch (Throwable t) {
            return;
        }
        boolean went = sessionEver ? sessionSeen && !session : videoSeen && !video;
        sessionEver |= session;
        sessionSeen = session;
        videoSeen = video;
        if (went && rgStatus == 1 && !phoneGone && "CarPlay".equals(lastSource)) {
            phoneGone = true;
            rgStatus = 0;
            log("the phone is gone (CarPlay's " + (sessionEver ? "session" : "cockpit video")
                    + " ended while it guided): the turn is taken back");
            push("CarPlay gone");
        }
    }

    /*
     * LOCK held. The phone is at another manoeuvre: the distance it gave belongs to the one before and is
     * taken back until it sends one for this manoeuvre. The integrations hand a new manoeuvre over first and
     * its distance right after, so in the usual case the number is back at once. But they send no distance
     * at all while the next manoeuvre is 20 km or more away ("out of BAP range" in both), and their
     * heartbeat repeats the last one they sent every two seconds: the box and the head-up display then
     * kept the manoeuvre before's "10 m" under the new arrow for 28 km (Q8, 2026-11-28, a roundabout
     * 48 km ahead). Without a distance the renderer draws the arrow alone. The repeated old value is
     * recognised by being the same value and unit; a new manoeuvre that happens to be exactly that far
     * away gets its number with the next change.
     */
    private static void passedDistance(String why) {
        if (distValue < 0) {
            return;
        }
        log("the distance of the manoeuvre before (" + distValue + " unit " + distUnit + ", \"" + distanceText()
                + "\") is taken back: " + why);
        passedValue = distValue;
        passedUnit = distUnit;
        passedRepeatSaid = false;
        distValue = -1;
        distUnit = 0;
        distFresh = false;
        bargraphOn = false;
    }

    /* BAP main elements of a roundabout (roundabouts, squares, prepare roundabout), as TurnAnimation.icon() */
    private static boolean roundabout(int element) {
        return element == 21 || element == 22 || element == 23 || element == 24 || element == 29;
    }

    /* LOCK held, before passedDistance(): the phone leaves a roundabout manoeuvre at its entry, see holdUntil */
    private static void maybeHold(String why, int newElement) {
        if (holdUntil != 0L || rgStatus != 1 || phoneGone || !roundabout(mainElement) || !distFresh
                || newElement == 26 || newElement == 27) {
            return;                         /* 26/27: the phone's next manoeuvre is leaving the roundabout itself */
        }
        int m = nextMeters();
        if (m < 0 || m > HOLD_AT_METERS) {
            return;
        }
        try {
            if (new File(HOLD_OFF).exists()) {
                return;
            }
        } catch (Throwable t) {
        }
        int deg = TurnAnimation.degrees(direction);    /* clockwise, -180 < deg <= 180; 0 = straight on */
        int arc = 180 - deg;
        long ms = arc * HOLD_MS_PER_QUARTER / 90L;
        if (ms < HOLD_MIN_MS) {
            ms = HOLD_MIN_MS;
        }
        if (ms > HOLD_MAX_MS) {
            ms = HOLD_MAX_MS;
        }
        holdUntil = System.currentTimeMillis() + ms;
        ++holds;
        log("roundabout: the phone moved on " + m + " m before it (" + why + ", element " + mainElement + " exit "
                + deg + " deg): its arrow stays for up to " + ms + " ms (" + holds + " so far)");
    }

    /* LOCK held. Why the roundabout hold is over, or null while it goes on. */
    private static String holdEnd() {
        if (rgStatus != 1 || phoneGone) {
            return "the guidance ended";
        }
        if (mainElement == 26 || mainElement == 27) {
            return "the phone says leave the roundabout";
        }
        int m = nextMeters();
        if (distFresh && m >= 0 && m <= HOLD_NEAR_METERS) {
            return "the next turn is " + m + " m away";
        }
        long left = holdUntil - System.currentTimeMillis();
        return left <= 0L ? "time up" : null;
    }

    /** The distance calls that reached the proxy so far; FarDistance* read it before handing the integration a distance. */
    public static int distanceCalls() {
        return distCalls;
    }

    /*
     * The phone's distance to the next turn, in metres, from the subclasses of the two integrations
     * (FarDistanceCarPlay, FarDistanceAA), right after the integration had it. Both integrations send nothing
     * at all from 20 km on ("out of BAP range" in their code): the box then showed the arrow with a faint
     * blinking "in" and no number while CarPlay said 186 km (tester-02, S6, 2026-12-01). When the integration
     * sent nothing for this distance (no call since callsBefore) and it is 20 km or more, it is shown here in
     * whole kilometres (whole miles when the phone's last unit was imperial) in the box, the head-up display
     * and the turn animation. BAP gets nothing more than before: whether the cockpit takes such values over
     * BAP is not known. Below 20 km the integration's own value counts as before.
     */
    public static void farDistance(String source, int meters, int callsBefore) {
        if (!fed || meters < FAR_METERS || distCalls != callsBefore) {
            return;
        }
        try {
            synchronized (LOCK) {
                if (phoneGone || rgStatus != 1 || mainElement < 0) {
                    return;
                }
                boolean imperial = tapUnit == 2 || tapUnit == 3 || tapUnit == 4 || tapUnit == 5 || tapUnit == 7;
                int value = imperial ? (meters + 805) / 1609 * 10 : (meters + 500) / 1000 * 10;
                int unit = imperial ? 4 : 1;
                if (!farOn) {
                    farOn = true;
                    farStaleValue = tapValue;
                    farStaleUnit = tapUnit;
                    log(source + ": the turn is " + meters + " m away, the integration sends no distance from 20 km on:"
                            + " shown as " + value / 10 + (imperial ? " mi" : " km") + " (box, head-up display, not BAP)"
                            + (tapValue >= 0 ? ", its repeated " + tapValue + " unit " + tapUnit + " is ignored meanwhile" : ""));
                }
                boolean changed = value != distValue || unit != distUnit || bargraphOn;
                distFresh = true;
                distValue = value;
                distUnit = unit;
                bargraphOn = false;
                lastSource = source;
                if (changed) {
                    push(source + " far distance");
                }
            }
        } catch (Throwable t) {
            note("far distance failed: " + t);
        }
    }

    /*
     * LOCK held. The phone's guidance ended: nothing of this route may be shown for the next one. Seen on
     * an A6, 2026-11-27: a route in one app, then one in another, and the box opened with the first app's
     * arrow, distance and arrival until the second app had sent its own. The phone integrations forget
     * what they sent when a route ends and send the next route's manoeuvre in full.
     */
    private static void forgetRoute() {
        holdUntil = 0L;
        destScene = false;
        distFresh = false;
        mainElement = -1;
        direction = 0;
        sideStreets = null;
        distValue = -1;
        distUnit = 0;
        passedValue = -1;
        bargraphOn = false;
        farOn = false;
        road = "";
        signPost = "";
        destSec = -1L;
        destMeters = -1;
        destUnit = 0;
        destInfo = null;
        lastDest = "";
        aaEtaStamp = -1L;
        aaEtaSize = -1L;
        aaEtaUsed = false;
    }

    /*
     * LOCK held, from the watcher. Android Auto's arrival from aa_navprobe.so (komo25): while Android Auto
     * guides, the seconds and metres in /tmp/aa_eta are the destination's, as CarPlay's integration gives
     * them. A stale file takes them back.
     */
    private static void aaArrival() {
        File f = new File(AA_ETA);
        if (!aaEtaNoted && f.exists()) {
            aaEtaNoted = true;
            log("Android Auto's arrival file is there (" + AA_ETA + ", file time " + f.lastModified() + ", Java "
                    + System.currentTimeMillis() + "); last source " + lastSource + ", guidance " + rgStatus
                    + (phoneGone ? ", phone gone" : ""));
        }
        if (!"AndroidAuto".equals(lastSource) || rgStatus != 1 || phoneGone) {
            return;
        }
        long mod = f.lastModified();
        long size = f.length();
        long now = System.currentTimeMillis();
        boolean fresh = mod != aaEtaStamp || size != aaEtaSize;
        if (fresh) {
            aaEtaStamp = mod;
            aaEtaSize = size;
            aaEtaChangedAt = now;
        }
        if (mod == 0L || (!fresh && now - aaEtaChangedAt > AA_ETA_FRESH_MS)) {
            if (aaEtaUsed) {
                aaEtaUsed = false;
                destSec = -1L;
                destMeters = -1;
                log("Android Auto's arrival: " + AA_ETA + (mod == 0L ? " gone" : " unchanged for "
                        + (now - aaEtaChangedAt) / 1000L + " s") + ", not shown any more");
                push("AndroidAuto arrival gone");
            }
            return;
        }
        if (!fresh) {
            return;
        }
        String line = null;
        BufferedReader r = null;
        try {
            r = new BufferedReader(new FileReader(f));
            line = r.readLine();
        } catch (IOException e) {
            return;
        } finally {
            if (r != null) {
                try {
                    r.close();
                } catch (IOException e) {
                }
            }
        }
        long sec = longValue(line, "seconds=");
        long m = longValue(line, "meters=");
        long unit = longValue(line, "unit=");
        if (sec < 0L && m < 0L) {
            return;
        }
        /* Android Auto's units: 1 m, 2 km, 3 km (one decimal), 4 mi, 5 mi (one decimal), 6 ft, 7 yd */
        int u = unit >= 4L && unit <= 7L ? 4 : 0;
        boolean changed = sec != destSec || (int) m != destMeters || u != destUnit || !aaEtaUsed;
        if (!aaEtaUsed) {
            log("Android Auto's arrival from " + AA_ETA + ": " + line + " (file time " + mod + ", Java " + now + ")");
        }
        aaEtaUsed = true;
        destSec = sec;
        destMeters = (int) m;
        destUnit = u;
        if (changed) {
            push("AndroidAuto arrival");
        }
    }

    /* the number after key in line, or -1 */
    private static long longValue(String line, String key) {
        if (line == null) {
            return -1L;
        }
        int i = line.indexOf(key);
        if (i < 0) {
            return -1L;
        }
        i += key.length();
        int j = i;
        while (j < line.length() && Character.isDigit(line.charAt(j))) {
            ++j;
        }
        if (j == i || j - i > 12) {
            return -1L;
        }
        return Long.parseLong(line.substring(i, j));
    }

    private static boolean same(byte[] a, byte[] b) {
        if (a == b) {
            return true;
        }
        if (a == null || b == null || a.length != b.length) {
            return false;
        }
        for (int i = 0; i < a.length; ++i) {
            if (a[i] != b[i]) {
                return false;
            }
        }
        return true;
    }

    /*
     * Called inside KOMOCaller's monitor, on the navigation's thread: no LOCK here. Remembers the
     * navigation's pair and, while the phone guides, hands on its first element with our manoeuvre.
     */
    private static Object[] viewArgs(String name, Object[] args) throws Exception {
        if (!"setRouteInfo".equals(name) || args == null || args.length != 1) {
            viewCall(name, args);
            return args;
        }
        RouteInfoElement[] in = (RouteInfoElement[]) args[0];
        audiPair = in;
        if (in != null && in.length > 1 && in[1] != null) {
            if (in[1].distancePrefix != null) {
                audiPrefix = in[1].distancePrefix;
            }
            if (in[1].decimalMark != null) {
                audiDecimal = in[1].decimalMark;
            }
        }
        record(2, "navigation's cockpit pair", describePair(in, false), describePair(in, true));
        RouteInfoElement turn = clusterTurn;
        if (turn == null || !komoOn()) {
            return args;
        }
        /*
         * komo27: Audi's navigation guides (started while the phone guides, before the next push or watcher
         * round took clusterTurn away): its pair goes through as it is. On tester-02's S6 its first pairs got
         * the phone's arrow for 3 s (2026-12-08, 302 s).
         */
        if (truth(ext, "rgActive")) {
            return args;
        }
        RouteInfoElement[] out = mix(in, turn);
        long n = ++swapped;
        if (n == 1 || n % 50 == 0) {
            log("cockpit box: put the phone's manoeuvre into the navigation's pair (" + n + " times so far)");
        }
        return new Object[] { out };
    }

    /*
     * What else the navigation's Java side tells the renderer (enableKomoView, notifyVisibility,
     * setKomoViewStyle): written down, because on an A6 the picture stopped following a few seconds after
     * a route in a second app had started (2026-11-27), while the pairs kept going out.
     */
    private static void viewCall(String name, Object[] args) {
        if ("setKomoViewStyle".equals(name) && args != null && args.length == 1 && args[0] instanceof Number) {
            TurnAnimation.viewStyle(((Number) args[0]).intValue());     /* the box's style follows it (CMD_BOX_VIEW) */
        }
        if ("toString".equals(name) || "hashCode".equals(name) || "equals".equals(name) || viewCalls >= 300) {
            return;
        }
        ++viewCalls;
        StringBuffer b = new StringBuffer("navigation -> renderer: ").append(name).append('(');
        for (int i = 0; args != null && i < args.length; ++i) {
            b.append(i > 0 ? ", " : "").append(args[i] instanceof Object[] ? "[" + ((Object[]) args[i]).length + "]"
                    : String.valueOf(args[i]));
        }
        log(b.append(')').toString());
    }

    /* The navigation's first element (destination) with the phone's manoeuvre as the second. No LOCK needed. */
    private static RouteInfoElement[] mix(RouteInfoElement[] audi, RouteInfoElement turn) throws Exception {
        RouteInfoElement first = audi != null && audi.length > 0 && audi[0] != null ? copy(audi[0]) : blankFirst();
        RouteInfoElement second = copy(turn);
        String prefix = audiPrefix;
        /* no number, no "in": the box would show it alone (komo29) */
        second.distancePrefix = turn.distance < 0 ? "" : prefix != null ? prefix : "in";
        /* the turn element went without a mark only for a far distance (markFor()) */
        second.decimalMark = turn.distance >= 0 && turn.decimalMark == null ? null : decimalMark();
        first.distanceToManeuver = second.distanceToManeuver;   /* as updateNextManeuver() does */
        applyDest(first);
        return new RouteInfoElement[] { first, second };
    }

    private static boolean komoOn() {
        try {
            return new File(KOMO_MARKER).exists() && ModSettings.on(ModSettings.TURN_BOX, true);
        } catch (Throwable t) {
            return false;
        }
    }

    /*
     * LOCK held. The phone's state changed: send it to the cockpit's view, or hand the box back. While Audi's
     * navigation guides (audi) the box is its own: clusterTurn goes, and its pairs pass unchanged (komo27).
     */
    private static void cluster(String why, boolean audi) {
        boolean active = komoOn() && rgStatus == 1 && mainElement >= 0 && !audi;
        if (!active && !clusterSent && clusterTurn == null) {
            return;
        }
        RouteInfoElement turn = active ? turn(1) : null;
        clusterTurn = turn;
        if (clusterView == null) {
            hookCluster();
        }
        Object v = clusterView;
        if (v == null) {
            clusterSent = false;
            return;
        }
        try {
            RouteInfoElement[] pair = audiPair;
            RouteInfoElement[] out = active ? mix(pair, turn) : pair;
            if (out == null && showOn() && !audi) {
                out = new RouteInfoElement[] { blank(), blank() };      /* the hook needs a call to notice the end */
            }
            if (out != null) {
                call(v, "setRouteInfo", new Class[] { out.getClass() }, new Object[] { out });
                ++clusterPushes;
            }
            clusterSent = active;
            String line = active
                    ? "turn element " + mainElement + " direction " + direction + ", road \"" + road + "\""
                    : (out == null ? "handed back (the navigation sent none)"
                            : out == pair ? "handed back (the navigation's last pair)" : "handed back (blank pair)");
            if (!line.equals(lastBox)) {
                lastBox = line;
                log("cockpit box " + clusterPushes + " (" + why + "): " + line
                        + (active ? ", distance " + distValue + " unit " + distUnit + " (\"" + distanceText()
                                + "\"); sent " + describePair(out, true) : ""));
            }
        } catch (Throwable t) {
            note("cockpit box: sending failed: " + t);
        }
    }

    private static boolean showOn() {
        try {
            return new File(SHOW_MARKER).exists() && ModSettings.on(ModSettings.TURN_BOX, true);
        } catch (Throwable t) {
            return false;
        }
    }

    /*
     * LOCK held. While the phone guides and Audi's navigation does not: tell the cockpit's KDK handler
     * that guidance runs and that the renderer has a picture, so it publishes "KDK visible". Taken back
     * when the phone stops or the marker goes; left alone as soon as Audi guides itself.
     */
    private static void showBox(String why) {
        boolean want = showOn() && rgStatus == 1 && mainElement >= 0;
        /*
         * komo_tab: no box while the cockpit shows the map and that map is the phone's, which draws its own turn
         * card and arrival. In every other tab the cockpit keeps the box (A6, 2026-11-28), as with Audi's own
         * guidance. Only the handler's "guidance runs" is taken back; the scene stays up and current, so the box
         * is there at once when the tab changes.
         */
        boolean hide = want && tabHides();
        if (hide != tabHidden) {
            tabHidden = hide;
            log("cockpit box: " + (hide ? "hidden while the cockpit shows the phone's map (komo_tab)"
                    : "the cockpit's tab no longer hides it"));
        }
        if (hide) {
            want = false;
            why = why + ", map tab";
        }
        if (!want && !kdkForced) {
            return;
        }
        Object x = findExt();
        if (x == null) {
            return;
        }
        try {
            Object k = field(x, "clusterKDKHandler");
            if (k == null) {
                note("cockpit box: the navigation has no KDK handler");
                return;
            }
            boolean audi = truth(x, "rgActive");
            boolean hook = new File(HOOK_SWITCH).exists();
            Class[] flag = new Class[] { Boolean.TYPE };
            if (want) {
                if (audi) {
                    if (kdkForced) {
                        kdkForced = false;
                        kdkForcedVisible = false;
                        log("cockpit box: Audi's navigation guides now, the box is its own again: " + kdkState(k));
                    }
                    return;
                }
                /* with the hook the renderer says itself when it has a picture; then only "guidance runs" is ours */
                if (kdkForced && truth(k, hook ? "rgActive" : "kdkAvailable")) {
                    return;
                }
                call(k, "updateRgActive", flag, new Object[] { Boolean.TRUE });
                if (!hook) {
                    call(k, "updateKOMOViewVisible", flag, new Object[] { Boolean.TRUE });
                    kdkForcedVisible = true;
                }
                ++kdkAsserts;
                String state = kdkState(k);
                if (!kdkForced || !state.equals(lastKdk) || kdkAsserts % 20 == 0) {
                    log("cockpit box: asked the cockpit to show it without an Audi route (" + kdkAsserts
                            + " times so far, " + why + ", " + (hook ? "picture reported by the renderer" : "picture set by hand")
                            + ", " + k.getClass().getName() + "): " + state);
                }
                lastKdk = state;
                kdkForced = true;
            } else {
                kdkForced = false;
                if (!audi) {
                    if (kdkForcedVisible) {
                        call(k, "updateKOMOViewVisible", flag, new Object[] { Boolean.FALSE });
                    }
                    call(k, "updateRgActive", flag, new Object[] { Boolean.FALSE });
                }
                kdkForcedVisible = false;
                log("cockpit box: no longer asking for it (" + why + "): " + kdkState(k));
            }
        } catch (Throwable t) {
            note("cockpit box: asking the cockpit to show it failed: " + t);
        }
    }

    /*
     * What the cockpit tells the navigation about its own display (komo11). The mod's wrappers around the
     * navigation's cockpit interfaces call this on the cockpit's thread: CombiBAPServiceNaviListenerWrapper for
     * the BAP indications (0 map visibility, 1 map view, 2 presentation, 3 route guidance type) and
     * IMapClusterServiceWrapper for what the navigation makes of them (4 map context shown or hidden, 5 view
     * size). One line when a kind's text changes, so a drive with a few changes of the cockpit's tab shows
     * which of them tells "the map is not on screen": Audi's own guidance shows its box in every tab, and the
     * phone's box should come back there as well. Takes no LOCK and never throws.
     */
    public static void cockpit(int kind, String what) {
        try {
            synchronized (COCKPIT) {
                if (kind < 0 || kind >= cockpitLast.length || what == null || what.equals(cockpitLast[kind])
                        || cockpitLines >= 400) {
                    return;
                }
                cockpitLast[kind] = what;
                ++cockpitLines;
            }
            if (readLevel() > 0 || komoOn() || showOn()) {
                log("cockpit: " + what);
            }
        } catch (Throwable t) {
        }
    }

    private static boolean tabHides() {
        try {
            return mapShown && !boxOnMap() && (aaMapShown || new File(PHONE_MAP).exists());
        } catch (Throwable t) {
            return false;
        }
    }

    private static final String MAP_STORE = "/mnt/ota/modkit/turn_box_on_map.txt";

    /**
     * The box stays over the phone's map: what the cockpit menu's row "Turn Box on Map" stored (TurnBoxSetting,
     * "1" or "0" in its file), and before the row was ever used the installer's choice (no komo_tab). Looked up
     * every time, as the switch file was before.
     */
    static boolean boxOnMap() {
        File f = new File(MAP_STORE);
        if (f.exists() && f.length() > 0L) {
            FileInputStream in = null;
            try {
                in = new FileInputStream(f);
                return in.read() == '1';
            } catch (Throwable t) {
            } finally {
                if (in != null) {
                    try {
                        in.close();
                    } catch (Throwable t) {
                    }
                }
            }
        }
        return !new File(TAB_SWITCH).exists();
    }

    /**
     * A row of the cockpit menu's "Smartphone Cockpit" submenu was switched (ModSettings: box, head-up display,
     * flag, animation). The switches are read where they are used, as the switch files are; this only makes
     * the watcher look at once and tells the animation. No LOCK, never throws, and no file of the log: the
     * caller is the HMI's thread, and a write to the log on the flash can hang for seconds (A6, 2026-12-08,
     * menue7: the menu stood still for 4.7 s behind one), so the line goes to a thread of its own.
     */
    public static void settingChanged(String what) {
        later("cockpit menu: " + what);
        boxOnMapChanged();
        try {
            TurnAnimation.settingChanged();
        } catch (Throwable t) {
        }
    }

    /** The menu row was switched (TurnBoxSetting): the watcher looks at once. No LOCK, never throws. */
    public static void boxOnMapChanged() {
        try {
            synchronized (WAKE) {
                woken = true;
                WAKE.notifyAll();
            }
        } catch (Throwable t) {
        }
    }

    /**
     * Android Auto's map took the cockpit or gave it back (KombiMapGuard: its video runs and the Smartphone
     * Map checkbox is on). Google's map draws its own turn card like CarPlay's, so komo_tab takes the box away
     * there as well (A6, 2026-11-28: the box stayed next to it). No LOCK, never throws.
     */
    public static void aaMap(boolean shown) {
        try {
            if (aaMapShown == shown) {
                return;
            }
            aaMapShown = shown;
            if (readLevel() > 0 || komoOn() || showOn()) {
                log("cockpit: Android Auto's map " + (shown ? "is in the cockpit" : "left the cockpit"));
            }
            synchronized (WAKE) {
                woken = true;
                WAKE.notifyAll();
            }
        } catch (Throwable t) {
        }
    }

    /** The cockpit's map area came or went (IMapClusterServiceWrapper): the watcher looks at once. No LOCK. */
    public static void mapContext(boolean shown) {
        mapShown = shown;
        cockpit(4, shown ? "the navigation's cockpit map goes to a shown context" : "the navigation's cockpit map goes to the hidden context");
        try {
            synchronized (WAKE) {
                woken = true;           /* also when the watcher is in the middle of a round */
                WAKE.notifyAll();
            }
        } catch (Throwable t) {
        }
    }

    /* LOCK held. The handler's inputs, written down when they change: who switched the box on or off. */
    private static void watchBox() {
        if (!showOn() && !komoOn()) {
            return;
        }
        try {
            Object x = ext;
            Object k = x != null ? field(x, "clusterKDKHandler") : null;
            if (k == null) {
                return;
            }
            String state = kdkState(k) + "; navigation rgActive " + truth(x, "rgActive") + ", phone guiding "
                    + (rgStatus == 1 && mainElement >= 0);
            if (!state.equals(lastKdkWatch)) {
                lastKdkWatch = state;
                log("cockpit box state: " + state);
            }
        } catch (Throwable t) {
            note("cockpit box: reading the handler failed: " + t);
        }
    }

    private static String kdkState(Object k) {
        try {
            return "komoViewEnabled " + field(k, "komoViewEnabled") + ", komoViewVisible " + field(k, "komoViewVisible")
                    + ", rgActive " + field(k, "rgActive") + ", isInStandBy " + field(k, "isInStandBy") + ", clamp15 "
                    + field(k, "clamp15") + " -> kdkAvailable " + field(k, "kdkAvailable") + ", kdkVisible "
                    + field(k, "kdkVisible") + "; layout: stack design " + opt(k, "isStackDesignActive") + ", big stage "
                    + opt(k, "isInBigStage") + ", intersection map plus " + opt(k, "isIntersectionMapPlusVisible")
                    + ", bar graph rendered " + opt(k, "bargraphRendered");
        } catch (Throwable t) {
            return "state not readable: " + t;
        }
    }

    /* LOCK held. Puts the proxy in front of the cockpit's DSIKOMOView (KOMOService.komoCaller.komoView). */
    private static void hookCluster() {
        try {
            Object x = findExt();
            if (x == null) {
                return;
            }
            Object service = call(x, "getKomoService", new Class[0], new Object[0]);
            Object caller = service != null ? field(service, "komoCaller") : null;
            if (caller == null) {
                note("cockpit box: no KOMOCaller in the navigation's KOMOService");
                return;
            }
            synchronized (caller) {
                Object cur = field(caller, "komoView");
                if (cur == null) {
                    clusterView = null;
                    clusterProxy = null;
                    note("cockpit box: the view service is not registered yet");
                    return;
                }
                if (cur == clusterProxy) {
                    return;
                }
                Class ifc = Class.forName("org.dsi.ifc.komoview.DSIKOMOView");
                Object p = Proxy.newProxyInstance(ifc.getClassLoader(), new Class[] { ifc },
                        new HudTurnFeed(cur, "cockpit view", true));
                setField(caller, "komoView", p);
                clusterCaller = caller;
                clusterView = cur;
                clusterProxy = p;
            }
            log("cockpit box: hooked " + clusterView.getClass().getName() + " (KOMOCaller.komoView)");
        } catch (Throwable t) {
            note("cockpit box: hooking the view service failed: " + t);
        }
    }

    /* LOCK held. Marker gone: the real service goes back into KOMOCaller. */
    private static void unhookCluster() {
        Object caller = clusterCaller;
        Object p = clusterProxy;
        Object real = clusterView;
        clusterTurn = null;
        if (caller == null || p == null) {
            return;
        }
        try {
            synchronized (caller) {
                if (field(caller, "komoView") == p) {
                    setField(caller, "komoView", real);
                }
            }
            log("cockpit box: switched off, the view service is back in place");
        } catch (Throwable t) {
            note("cockpit box: unhooking failed: " + t);
        }
        clusterProxy = null;
        clusterView = null;
        clusterCaller = null;
        clusterSent = false;
    }

    /*
     * LOCK held. Keeps /tmp/komo_follow for the hook in navStartup. Returns true when it changed, so the
     * caller can send a pair for the hook to notice.
     */
    private static boolean followFlag(String why) {
        boolean box = showOn();
        boolean hud = hudScene();
        int want = -1;
        String text = null;
        if ((box || hud) && rgStatus == 1 && mainElement >= 0) {
            if (truth(findExt(), "rgActive")) {
                want = 0;
                text = "0";
            } else {
                char scene = destination() ? '5' : '1';
                /* one byte is for both views (and all an older hook reads); two bytes: the cockpit's, the head-up display's */
                text = box && hud ? String.valueOf(scene) : (box ? scene : '0') + "" + (hud ? scene : '0');
                want = (scene - '0') * 100 + (box ? 10 : 0) + (hud ? 1 : 0);
            }
        }
        if (want == followState) {
            return false;
        }
        try {
            File f = new File(FOLLOW_FLAG);
            if (want < 0) {
                f.delete();
            } else {
                FileOutputStream out = new FileOutputStream(f);
                try {
                    out.write(text.getBytes());
                } finally {
                    out.close();
                }
            }
            if (followState != -2 || want >= 0) {
                log("follow flag for the navigation's renderer: "
                        + (want < 0 ? "removed" : want == 0 ? "0 (Audi guides, hands off)"
                                : text + " (" + (want >= 500 ? "destination scene, " + nextMeters() + " m to go" : "follow scene")
                                        + (box && hud ? ", cockpit and head-up display" : box ? ", cockpit only" : ", head-up display only")
                                        + ")")
                        + " (" + why + ")");
            }
            /* the pair that follows a change goes to the cockpit's view when the change is about it */
            tickBox = boxIn(followState) || boxIn(want) || followState == 0 || want == 0;
            followState = want;
            return true;
        } catch (Throwable t) {
            note("writing " + FOLLOW_FLAG + " failed: " + t);
            return false;
        }
    }

    /* Does this state of the flag file ask for a scene in the cockpit's view? */
    private static boolean boxIn(int state) {
        return state >= 100 && (state / 10) % 10 == 1;
    }

    /*
     * The head-up display's view gets its scene from the hook when the HUD feed is on (hud_feed) and the
     * hook is armed (komo_hook); the box in the cockpit is a matter of komo_show alone. So the arrow on the
     * head-up display does not need the box.
     */
    private static boolean hudScene() {
        try {
            return readLevel() > 0 && new File(HOOK_SWITCH).exists();
        } catch (Throwable t) {
            return false;
        }
    }

    /*
     * LOCK held. The destination scene (switch cluster/komo_dest): once the phone's next manoeuvre is the
     * arrival and it is DEST_METERS away or nearer, and from then on until the manoeuvre changes or the
     * guidance ends, so a distance that jumps back does not flip the picture. The distance has to be one
     * the phone gave after the arrival became the next manoeuvre: right after the last turn the value is
     * still that turn's few metres.
     */
    private static boolean destination() {
        if (destForced()) {
            return true;
        }
        if (mainElement != ELEMENT_DESTINATION) {
            destScene = false;
            return false;
        }
        if (!destScene) {
            int m = nextMeters();
            try {
                destScene = distFresh && m >= 0 && m <= DEST_METERS && new File(DEST_SWITCH).exists()
                        && ModSettings.on(ModSettings.FLAG, true);
            } catch (Throwable t) {
                destScene = false;
            }
        } else {
            /* the menu's Destination Flag switched off while the flag is up: it goes at once (tester-02,
             * S6, dev9, 2026-12-13: it stayed until the next route) */
            try {
                if (!ModSettings.on(ModSettings.FLAG, true)) {
                    destScene = false;
                }
            } catch (Throwable t) {
            }
        }
        return destScene;
    }

    /*
     * For a look at the scene in a parked car, where the phone's next manoeuvre is "start on ..." and never the
     * arrival: a komo_dest that begins with "t" (echo test > komo_dest) shows the destination scene for the
     * whole route.
     */
    private static boolean destForced() {
        FileInputStream in = null;
        try {
            File f = new File(DEST_SWITCH);
            if (!f.exists() || f.length() == 0L) {
                return false;
            }
            in = new FileInputStream(f);
            return in.read() == 't';
        } catch (Throwable t) {
            return false;
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable t) {
                }
            }
        }
    }

    /* The distance to the next manoeuvre in metres, from the BAP tenths; -1 when the phone gave none. */
    private static int nextMeters() {
        if (distValue < 0) {
            return -1;
        }
        long v = distValue;
        switch (distUnit) {
            case 0: return (int) (v / 10L);                 /* m */
            case 1: case 6: return (int) (v * 100L);        /* km */
            case 2: return (int) (v * 9144L / 100000L);     /* yd */
            case 3: return (int) (v * 3048L / 100000L);     /* ft */
            case 4: case 7: return (int) (v * 1609L / 10L); /* mi */
            case 5: return (int) (v * 402L / 10L);          /* quarter miles */
            default: return -1;
        }
    }

    /* LOCK held. The flag changed without a change at the phone, or the watcher's turn came: send what is current once more. */
    private static void tick() {
        try {
            Object v = clusterView;
            if (v != null && tickBox) {
                RouteInfoElement turn = clusterTurn;
                RouteInfoElement[] audi = audiPair;
                RouteInfoElement[] out = turn != null ? mix(audi, turn)
                        : audi != null ? audi : new RouteInfoElement[] { blank(), blank() };
                call(v, "setRouteInfo", new Class[] { out.getClass() }, new Object[] { out });
            }
            Object h = handler;
            if (h != null) {
                Object hv = field(h, "dsiKOMOView");
                Object cur = field(h, "routeInfoElements");
                if (hv != null && cur instanceof RouteInfoElement[]) {
                    call(hv, "setRouteInfo", new Class[] { cur.getClass() }, new Object[] { cur });
                }
            }
        } catch (Throwable t) {
            note("sending the current pair again failed: " + t);
        }
    }

    /* LOCK held */
    private static void push(String why) {
        if (holdUntil != 0L) {
            String end = holdEnd();
            if (end == null) {
                return;                     /* the roundabout stays on box, head-up display and animation */
            }
            holdUntil = 0L;
            log("roundabout: hold over (" + end + "), the phone's turn now (" + why + ")");
        }
        try {
            destRefresh();
        } catch (Throwable t) {
            destInfo = null;
            note("working out the phone's arrival failed: " + t);
        }
        /*
         * komo27: while Audi's own navigation guides, box and head-up display are its own (the hook's scene
         * already was, navhook8). Nothing of the phone goes to the cockpit's view, the HUD handler or the turn
         * animation; the phone's route data is kept, so it comes back when Audi stops and the phone still guides.
         */
        boolean audi = truth(findExt(), "rgActive");
        boolean phone = rgStatus == 1 && mainElement >= 0 && !phoneGone;
        if (audi != audiGuided && phone) {
            log(audi ? "Audi's navigation guides: box and head-up display are its own while it does (" + why + ")"
                    : "Audi's navigation does not guide: the phone's turn goes to box and head-up display (" + why + ")");
        }
        audiGuided = audi;
        followFlag(why);
        cluster(why, audi);
        showBox(why);
        numberWatch(why, audi);
        TurnAnimation.update(rgStatus == 1 && !phoneGone && !audi, mainElement, direction, sideStreets, nextMeters(),
                distanceText(), "CarPlay".equals(lastSource));
        int level = readLevel();
        boolean active = level > 0 && rgStatus == 1 && mainElement >= 0 && !audi;
        if (!active && !sentActive) {
            return;                         /* nothing of ours is on the display */
        }
        Object h = findHandler();
        if (h == null) {
            return;
        }
        if (level == 0 && sentActive) {
            /* the cockpit menu switched the display off and the phone's call came before the watcher: as there */
            holdRg = true;
            try {
                send(h, level, active, audi, why);
            } finally {
                holdRg = false;
            }
            rgLater = audi ? null : h;
            if (!audi) {
                styleOff(h);
            }
            offAt = System.currentTimeMillis();
            offLines = 0;
            return;
        }
        send(h, level, active, audi, why);
    }

    /*
     * LOCK held. How long box and head-up display show the arrow without a number (only "in" next to it),
     * one line each time the number comes back: tester-02 saw a short "in" alone now and then (S6,
     * 2026-12-02), and the log said nothing about each distance. At most 300 lines a run.
     */
    private static void numberWatch(String why, boolean audi) {
        boolean shown = rgStatus == 1 && mainElement >= 0 && !phoneGone && !audi;
        boolean missing = shown && distValue < 0;
        long now = System.currentTimeMillis();
        if (missing && noNumberSince == 0) {
            noNumberSince = now;
            noNumberWhy = why;
        } else if (!missing && noNumberSince != 0) {
            if (noNumberLines < 300) {
                ++noNumberLines;
                log("box and head-up display without a distance for " + (now - noNumberSince) + " ms (from "
                        + noNumberWhy + " to " + why + (shown ? ", now \"" + distanceText() + "\")"
                                : audi ? ", Audi's navigation guides)" : ", guidance ended)"));
            }
            noNumberSince = 0;
        }
    }

    /*
     * LOCK held. audi: Audi's own navigation guides. Then the handler's "guidance runs" is the navigation's
     * and stays as it is (komo27): taking it back left tester-02's head-up display empty while Audi guided
     * (S6, 2026-12-08), because the navigation tells the handler only when its own guidance changes.
     */
    private static void send(Object h, int level, boolean active, boolean audi, String why) {
        RouteInfoElement first = null;
        RouteInfoElement second = null;
        String back = "";
        try {
            if (active != sentActive && (active || !audi) && !holdRg) {
                call(h, "updateRgActive", new Class[] { Boolean.TYPE },
                        new Object[] { active ? Boolean.TRUE : Boolean.FALSE });
            }
            if (active) {
                first = follow();
                second = turn(level);
                RouteInfoElement[] pair = new RouteInfoElement[] { first, second };
                call(h, "setRouteInfo", new Class[] { pair.getClass() }, new Object[] { pair });
                ourPair = pair;
            } else {
                back = handBack(h, audi);
            }
            sentActive = active;
            ++pushes;
        } catch (Throwable t) {
            note("handing the turn to the HUD handler failed: " + t);
            return;
        }
        String text = active || !audi ? text(active) : audiText();
        /* one line per manoeuvre, not per distance step: the log is small */
        String line = active
                ? "turn element " + mainElement + " direction " + direction
                        + " side streets " + (second.maneuverDescriptor.length - 1)
                        + ", road \"" + road + "\""
                : "cleared (" + back + (audi ? ", Audi guides: its guidance flag left alone" : "") + ")";
        if (!line.equals(lastPush)) {
            lastPush = line;
            log("push " + pushes + " (" + why + "): " + line
                    + (active ? ", distance " + distValue + " unit " + distUnit + " (\"" + distanceText() + "\")" : "")
                    + "; " + text);
        }
        if (active) {
            String f = describe(first, false);
            if (!f.equals(lastFirst)) {
                lastFirst = f;
                log("first element (copy of the navigation's followInfoRIE): " + describe(first, true));
            }
            /*
             * The head-up display's own second element, as it was sent: the cockpit's pair is logged in
             * full elsewhere, this one was not, and a field missing only here (the decimal mark) stayed
             * unseen in every log. Once per manoeuvre, and again when its unit or its other fixed fields change.
             */
            String g = describe(second, false);
            if (!g.equals(lastSecond)) {
                lastSecond = g;
                log("second element (the head-up display's): " + describe(second, true));
            }
        }
        String state = handlerState(h);
        if (!state.equals(lastState)) {
            lastState = state;
            log("HUD handler: " + state);
        }
    }

    /* The phone's guidance ended: let the navigation put its own pair back, as its updateKOMOFollowInfo() does. */
    private static String handBack(Object h, boolean audi) throws Throwable {
        Object old = ourPair;
        ourPair = null;
        if (ext != null) {
            try {
                call(ext, "updateKOMOFollowInfo", new Class[0], new Object[0]);
                if (audi && old != null && field(h, "routeInfoElements") == old) {
                    return keptPair(h);
                }
                return "navigation's own pair restored";
            } catch (Throwable t) {
                note("updateKOMOFollowInfo() failed, sending a blank pair: " + t);
            }
        }
        RouteInfoElement[] pair = new RouteInfoElement[] { blank(), blank() };
        call(h, "setRouteInfo", new Class[] { pair.getClass() }, new Object[] { pair });
        ourPair = pair;
        return "blank pair";
    }

    /*
     * komo33. Audi's navigation took over and updateKOMOFollowInfo() left the phone's last pair in the HUD handler:
     * FranzMaier's head-up display (S6, P2873, dev31, 2026-12-18, in his garage, Audi's guidance "offroad") showed
     * the phone's right arrow and Google's street after 4 of 9 switches from Google Maps to Audi, then nothing; the
     * one switch that drew Audi's arrow had Audi's pair there. The stock method sets the handler's pair last, after
     * the cockpit's, inside a catch-all, so a failure on the way leaves ours. The navigation's own cockpit pair
     * (the one it sent last through the view proxy: the same follow element, and while offroad the same second
     * element as for the head-up display) goes to the handler instead, a blank pair when there is none yet.
     */
    private static String keptPair(Object h) throws Throwable {
        RouteInfoElement[] own = audiPair;
        boolean mine = own != null && own.length == 2 && own[0] != null && own[1] != null;
        RouteInfoElement[] pair = mine ? new RouteInfoElement[] { own[0], own[1] }
                : new RouteInfoElement[] { blank(), blank() };
        call(h, "setRouteInfo", new Class[] { pair.getClass() }, new Object[] { pair });
        if (keptLines < 20) {
            ++keptLines;
            Object follow = null;
            try {
                follow = field(ext, "followInfoRIE");
            } catch (Throwable t) {
            }
            log("HUD handler: the phone's pair was still there after updateKOMOFollowInfo() (followInfoRIE "
                    + (follow == null ? "null" : "set") + "), sent " + (mine ? "the navigation's cockpit pair " : "a blank pair ")
                    + describePair(pair, true));
        }
        return mine ? "navigation's cockpit pair put in, its own had not replaced ours"
                : "blank pair put in, its own had not replaced ours";
    }

    /*
     * The text path. Stock (refreshDistanceToNextManeuver / refreshStreetMode): value in BAP tenths,
     * unit through convertBAP2KOMONavDistanceUnit, third argument "not showing the bar graph", street
     * only while the bar graph shows; without guidance -1 / 255 / false and "". The trial sends
     * distance and street together, to see which of them the display takes.
     */
    private static String text(boolean active) {
        Object c = hudCaller;
        if (c == null) {
            return "text path: no HUD caller";
        }
        long v = -1L;
        int u = 255;
        boolean valid = false;
        String r = "";
        if (active) {
            if (distValue >= 0) {
                v = distValue;
                u = navInfoUnit(distUnit);
                valid = true;
            }
            r = road;
        }
        try {
            call(c, "setDistanceToNextManeuver", new Class[] { Long.TYPE, Integer.TYPE, Boolean.TYPE },
                    new Object[] { new Long(v), new Integer(u), valid ? Boolean.TRUE : Boolean.FALSE });
            call(c, "setTurnToStreet", new Class[] { "".getClass(), "".getClass() }, new Object[] { r, "" });
            textValue = v;
            textUnit = u;
            textValid = valid;
            textRoad = r;
            textSent = active;
            return "text path: distance " + v + " unit " + u + " valid " + valid + ", street \"" + r + "\""
                    + (active ? " (phone bar graph " + bargraphOn + ")" : "");
        } catch (Throwable t) {
            note("the HUD text path failed: " + t);
            return "text path: failed";
        }
    }

    /*
     * LOCK held. The phone's turn leaves while Audi's navigation guides (komo27): text(false) would write
     * -1 / 255 / false and no street over Audi's distance. The navigation's own refreshDistanceToNextManeuver()
     * (protected, stock) sends its last distance and street to the head-up display's caller again, as it does
     * itself at every distance step; failing that, the text is left to its next step.
     */
    private static String audiText() {
        if (!textSent) {
            return "text path: the navigation's";
        }
        textSent = false;
        Object x = ext;
        if (x == null) {
            return "text path: left to the navigation (no extension)";
        }
        try {
            callDeclared(x, "refreshDistanceToNextManeuver");
            return "text path: the navigation's own distance and street sent again";
        } catch (Throwable t) {
            note("refreshDistanceToNextManeuver() failed, the text is left to the navigation's next step: " + t);
            return "text path: left to the navigation";
        }
    }

    /* A method without arguments, also a protected or private one, looked up through the superclasses. */
    private static Object callDeclared(Object o, String name) throws Throwable {
        for (Class c = o.getClass(); c != null; c = c.getSuperclass()) {
            Method m;
            try {
                m = c.getDeclaredMethod(name, new Class[0]);
            } catch (NoSuchMethodException e) {
                continue;
            }
            m.setAccessible(true);
            try {
                return m.invoke(o, new Object[0]);
            } catch (InvocationTargetException e) {
                throw e.getTargetException();
            }
        }
        throw new NoSuchMethodException(name);
    }

    /* NaviClusterCommonExtension.convertBAP2KOMONavDistanceUnit of the stock code */
    private static int navInfoUnit(int bapUnit) {
        switch (bapUnit) {
            case 0: return 1;               /* m */
            case 1: case 6: return 2;       /* km */
            case 2: return 3;               /* yd */
            case 3: return 4;               /* ft */
            case 4: case 7: return 0;       /* mi */
            case 5: return 5;               /* quarter miles */
            default: return 255;
        }
    }

    /* The stock pair is { followInfoRIE, next manoeuvre }; updateNextManeuver() copies distanceToManeuver over. */
    private static RouteInfoElement follow() {
        RouteInfoElement e = null;
        try {
            Object f = ext != null ? field(ext, "followInfoRIE") : null;
            if (f instanceof RouteInfoElement) {
                e = copy((RouteInfoElement) f);
            }
        } catch (Throwable t) {
            e = null;
        }
        if (e == null) {
            e = blankFirst();
        }
        e.distanceToManeuver = distValue >= 0 ? distanceText() : null;
        applyDest(e);
        return e;
    }

    /* The phone's arrival and remaining distance into a first element. Reads volatile fields only. */
    private static void applyDest(RouteInfoElement first) {
        int[] d = destInfo;
        if (d == null) {
            return;
        }
        if (d[2] != 2) {
            first.etaHours = d[0];
            first.etaMinutes = d[1];
            first.etaTimeFormat = d[2];
        } else {
            /* no time from the phone: "not available" as in the navigation's own empty element, not 0:00 */
            first.etaHours = 0;
            first.etaMinutes = 0;
            first.etaTimeFormat = 2;
        }
        if (d[3] >= 0) {
            first.distance = d[3];
            first.distanceFormat = d[4];
            first.distanceUnit = destUnitText;
            if (first.decimalMark == null) {
                first.decimalMark = decimalMark();
            }
        }
    }

    /*
     * The decimal mark of the HMI's language. Audi's own elements carry it (BAPDistance.getSeparator());
     * the JVM's locale is not the HMI's (the car showed "21.5 km" with German set, 2026-11-27).
     */
    private static String decimalMark() {
        String mark = audiDecimal;
        if (mark == null) {
            mark = ownDecimal;
        }
        if (mark != null) {
            return mark;
        }
        /* Neither mark known: imperial units mean an English HMI, where a comma read "1,2 mi" (US e-tron,
         * P2873, CarPlay, 2026-12-06). BAP units: 2 yd, 3 ft, 4/7 mi, 5 quarter mi; destUnit 4 is miles. */
        return imperialUnit(distUnit) || destUnit == 4 ? "." : ",";
    }

    private static boolean imperialUnit(int unit) {
        return unit == 2 || unit == 3 || unit == 4 || unit == 5 || unit == 7;
    }

    /*
     * LOCK held. The mark for a turn element. A far distance (whole kilometres or miles from 20 on, see
     * farDistance()) goes without one: FollowModeSceneUtils::format_distance then cuts the tenth off and prints
     * "186 km" rather than "186,0 km".
     */
    private static String markFor() {
        boolean wide = distUnit == 1 || distUnit == 4 || distUnit == 6 || distUnit == 7;
        if (wide && distValue >= 200 && distValue % 10 == 0) {
            return null;
        }
        return decimalMark();
    }

    /* LOCK held. Asks the navigation's distance formatter for the mark, once it is reachable. */
    private static void readDecimal() {
        if (ownDecimal != null) {
            return;
        }
        try {
            Object x = findExt();
            Object f = x != null ? field(x, "bapDistanceFormatter") : null;
            if (f == null) {
                return;
            }
            Object d = call(f, "formatDistanceToDestination", new Class[] { Integer.TYPE, Boolean.TYPE },
                    new Object[] { new Integer(21500), Boolean.FALSE });
            Object s = d != null ? call(d, "getSeparator", new Class[0], new Object[0]) : null;
            if (s instanceof String && ((String) s).length() > 0) {
                ownDecimal = (String) s;
                log("decimal mark from the navigation's formatter: \"" + s + "\"");
            }
        } catch (Throwable t) {
            note("reading the decimal mark failed: " + t);
        }
    }

    /* LOCK held. Works out the arrival and the remaining distance from what the phone sent last. */
    private static void destRefresh() {
        readDecimal();
        if (rgStatus != 1 || mainElement < 0 || (destSec <= 0L && destMeters <= 0)) {
            destInfo = null;
            return;
        }
        int[] d = new int[] { 0, 0, 2, -1, 255 };
        String unit = null;
        /*
         * 0 s with a few metres to go is "less than a minute": the arrival is now (CarPlay showed "11:18 Ankunft"
         * at 11:18 for 8 m, the box "0:00", A6, 2026-11-28). 0 s with a long way to go is the moment before the
         * phone has worked out its time.
         */
        if (destSec > 0L || (destSec == 0L && destMeters > 0 && destMeters <= 1000)) {
            long now = localNow();
            if (now > 0L) {
                Calendar c = new GregorianCalendar(TimeZone.getTimeZone("GMT"));
                c.setTime(new Date(now + destSec * 1000L));
                d[0] = c.get(Calendar.HOUR_OF_DAY);
                d[1] = c.get(Calendar.MINUTE);
                d[2] = timeFormat();
            }
        }
        if (destMeters > 0) {
            if (destUnit == 4 || destUnit == 5 || destUnit == 7) {
                long tenths = Math.round(destMeters / 160.9344);
                d[3] = (int) (tenths >= 1000L ? Math.round(destMeters / 1609.344) * 10L : Math.max(tenths, 1L));
                d[4] = 2;
                unit = "mi";
            } else if (destMeters < 1000) {
                d[3] = (int) (Math.round(destMeters / 10.0) * 100L);
                d[4] = 0;
                unit = "m";
            } else {
                long tenths = Math.round(destMeters / 100.0);
                d[3] = (int) (tenths >= 1000L ? Math.round(destMeters / 1000.0) * 10L : tenths);
                d[4] = 1;
                unit = "km";
            }
        }
        destUnitText = unit;
        destInfo = d;
        String line = d[2] != 2 ? "arrival " + d[0] + ":" + (d[1] < 10 ? "0" : "") + d[1] + " (format " + d[2] + ")"
                : "no arrival time";
        if (!line.equals(lastDest)) {
            lastDest = line;
            log("destination from the phone: " + line + ", " + destSec + " s and " + destMeters + " m to go -> distance "
                    + d[3] + " format " + d[4] + " " + unit);
        }
    }

    /* LOCK held. The car's local time in milliseconds, 0 when it is not known. */
    private static long localNow() {
        try {
            Object x = findExt();
            if (x == null) {
                return 0L;
            }
            Class[] none = new Class[0];
            Object[] no = new Object[0];
            Object sys = call(field(x, "navigationEnv"), "system", none, no);
            Object clock = call(sys, "clock", none, no);
            Object local = call(call(clock, "localTime", none, no), "get", none, no);
            int kind = local instanceof Long && ((Long) local).longValue() > 0L ? 2 : 1;
            if (clockLogged < kind) {
                clockLogged = kind;
                log("clock: localTime " + local + ", utcTime " + call(call(clock, "utcTime", none, no), "get", none, no)
                        + ", timeZone " + call(call(clock, "timeZone", none, no), "get", none, no) + ", adjusted "
                        + call(call(clock, "adjusted", none, no), "get", none, no));
            }
            if (!(local instanceof Long)) {
                return 0L;
            }
            long v = ((Long) local).longValue();
            if (v <= 0L) {
                return 0L;
            }
            return v < 100000000000L ? v * 1000L : v;       /* seconds, should the clock count those */
        } catch (Throwable t) {
            note("reading the car's clock failed: " + t);
            return 0L;
        }
    }

    /* 0 = 24 h, 1 = 12 h; as updateArrivalTime() of the stock code: unit value 10 is 24 h */
    private static int timeFormat() {
        try {
            Class[] none = new Class[0];
            Object[] no = new Object[0];
            Object sys = call(field(ext, "navigationEnv"), "system", none, no);
            Object setting = call(call(call(call(sys, "units", none, no), "timeFormat", none, no), "setting", none, no),
                    "get", none, no);
            Object value = call(setting, "getUnitValue", none, no);
            return value instanceof Integer && ((Integer) value).intValue() != 10 ? 1 : 0;
        } catch (Throwable t) {
            return 0;
        }
    }

    private static RouteInfoElement copy(RouteInfoElement from) throws Exception {
        RouteInfoElement e = new RouteInfoElement();
        Field[] f = from.getClass().getFields();
        for (int i = 0; i < f.length; ++i) {
            if (!Modifier.isStatic(f[i].getModifiers())) {
                f[i].set(e, f[i].get(from));
            }
        }
        return e;
    }

    private static RouteInfoElement blank() {
        RouteInfoElement e = new RouteInfoElement();
        e.trafficInfo = new TrafficInfo();
        e.signPostInfo = "";
        return e;
    }

    /*
     * A first element when the navigation has not sent one since the start (komo18). The navigation's own
     * carries destinationIndex -1 without a stopover (A6 on P2711 and S6 on P2873, with and without a route);
     * a new element has 0, and the cockpit then draws the flag of stopover 1, a small "1" at the flag
     * (S6 2026-11-28, A6 2026-11-29: with the "1" in every start without a pair from the navigation, without
     * it in every start with one).
     */
    private static RouteInfoElement blankFirst() {
        RouteInfoElement e = blank();
        e.destinationIndex = -1;
        return e;
    }

    private static RouteInfoElement turn(int level) {
        RouteInfoElement e = blank();
        e.routeInfoElementType = RIE_MANEUVER;
        int sides = level >= 2 && sideStreets != null ? sideStreets.length : 0;
        ManeuverElement[] m = new ManeuverElement[1 + sides];
        m[0] = new ManeuverElement(mainElement, (short) direction, 0);
        for (int i = 0; i < sides; ++i) {
            m[1 + i] = new ManeuverElement(ELEMENT_SIDE_STREET, (short) (sideStreets[i] & 0xFF), 0);
        }
        e.maneuverDescriptor = m;
        e.elementIconIDs = new int[0];
        e.pOIElementNames = new String[0];
        e.prio1EventText = "";
        e.trafficDelayText = "";
        e.trafficInfo = null;               /* stock: none on a manoeuvre */
        e.streetIconID = -1;                /* stock: -1 = no road shield */
        e.exitIconId = -1;
        e.turnToStreet = road;
        e.signPostInfo = signPost;
        try {
            Object f = ext != null ? field(ext, "followInfoRIE") : null;
            if (f instanceof RouteInfoElement) {
                e.hourUnit = ((RouteInfoElement) f).hourUnit;
                e.minutesUnit = ((RouteInfoElement) f).minutesUnit;
                e.offroadText = ((RouteInfoElement) f).offroadText;
            }
        } catch (Throwable t) {
        }
        if (distValue >= 0) {
            String text = distanceText();
            e.distance = distValue;
            e.distanceFormat = komoUnit(distUnit);
            e.distanceToElement = text;
            e.distanceToManeuver = text;
            e.distanceUnit = unitText(distUnit);
            /*
             * FollowModeSceneUtils::format_distance prints the tenth only when it is given a decimal mark
             * ("%.1f", then "." replaced by the mark); without one it divides by ten and cuts off. The
             * cockpit's pair got the mark in mix(), the head-up display's pair did not: its "3 km" stood
             * next to the box's "3,9 km" (Q8, 2026-11-28). Audi's own element carries the mark in both.
             */
            e.decimalMark = markFor();
        } else {
            /* FollowModeSceneUtils::format_distance: a negative value empties number, unit and "in" */
            e.distance = -1;
        }
        return e;
    }

    /* UnitConverter.convertBapDistanceUnitToKomoViewUnit of the stock code */
    private static int komoUnit(int bapUnit) {
        switch (bapUnit) {
            case 0: return 0;               /* m */
            case 1: case 6: return 1;       /* km */
            case 2: return 3;               /* yd */
            case 3: return 4;               /* ft */
            case 4: case 7: return 2;       /* mi */
            case 5: return 5;               /* quarter miles */
            default: return 255;
        }
    }

    private static String unitText(int bapUnit) {
        switch (bapUnit) {
            case 0: return "m";
            case 1: case 6: return "km";
            case 2: return "yd";
            case 3: return "ft";
            case 4: case 5: case 7: return "mi";
            default: return "";
        }
    }

    /* BAP sends tenths: 3000 m-tenths = "300 m", 12 km-tenths = "1,2 km" */
    private static String distanceText() {
        if (distValue < 0) {
            return "";
        }
        String unit = unitText(distUnit);
        int whole = distValue / 10;
        int tenth = distValue % 10;
        boolean small = distUnit == 0 || distUnit == 2 || distUnit == 3;
        if (small || tenth == 0) {
            return whole + " " + unit;
        }
        String mark = decimalMark();
        return whole + mark + tenth + " " + unit;
    }

    /* LOCK held. CombiBAPListener.clusterService is the NaviClusterCommonExtension. */
    private static Object findExt() {
        if (ext != null) {
            return ext;
        }
        try {
            Object listener = CombiBAPServiceNaviListenerWrapper.lastTarget;
            if (listener == null) {
                note("the navigation has not registered its cluster listener yet");
                return null;
            }
            Object x = field(listener, "clusterService");
            if (x == null) {
                note("no clusterService in " + listener.getClass().getName());
                return null;
            }
            ext = x;
            return x;
        } catch (Throwable t) {
            note("looking for the navigation's cluster extension failed: " + t);
            return null;
        }
    }

    /* LOCK held */
    private static Object findHandler() {
        if (handler != null) {
            return handler;
        }
        try {
            Object x = findExt();
            if (x == null) {
                return null;
            }
            Object h = call(x, "getMOSTHUDKDKHandler", new Class[0], new Object[0]);
            if (h == null) {
                note("this car has no head-up display handler in the navigation (" + x.getClass().getName()
                        + ".getMOSTHUDKDKHandler() is null: not coded for the HUD picture)");
                return null;
            }
            Object c = null;
            try {
                c = call(x, "getKomoCallerHUD", new Class[0], new Object[0]);
            } catch (Throwable t) {
                note("no HUD text path (getKomoCallerHUD): " + t);
            }
            hudCaller = c;
            handler = h;
            log("HUD handler found: " + h.getClass().getName() + ", text path "
                    + (c != null ? c.getClass().getName() : "MISSING"));
            return h;
        } catch (Throwable t) {
            note("looking for the HUD handler failed: " + t);
            return null;
        }
    }

    private static void startWatch() {
        synchronized (LOCK) {
            if (watching) {
                return;
            }
            watching = true;
        }
        try {
            Thread t = new Thread(new HudTurnFeed(null, "watch"), "HudTurnFeedWatch");
            t.setDaemon(true);
            /*
             * Normal priority (komo31). At the lowest priority the first change of the cockpit's tab was answered
             * after five seconds while the unit was still starting (A6, 2026-11-28); one below normal still left
             * the watcher without CPU for 20 to 70 s while the HMI started (A6, 2026-12-10: the hook's lines of
             * 43 and 78 s copied at 105 s, no beat in between), so a phone that guided from the start got its box
             * only with its next turn, up to 75 s late. QNX schedules strictly by priority; KombiMapGuard had the
             * same at minimum priority. The watcher's round is short.
             */
            t.setPriority(Thread.NORM_PRIORITY);
            t.start();
        } catch (Throwable t) {
            log("watcher not started: " + t);
        }
    }

    public void run() {
        int late = 0;
        for (;;) {
            long t0 = System.currentTimeMillis();
            try {
                synchronized (WAKE) {
                    if (!woken) {
                        WAKE.wait(WATCH_MS);    /* or sooner, when the cockpit's tab changed */
                    }
                    woken = false;
                }
            } catch (Throwable t) {
                return;
            }
            long t1 = System.currentTimeMillis();
            try {
                synchronized (LOCK) {
                    watch();
                }
            } catch (Throwable t) {
                note("watch failed: " + t);
            }
            long t2 = System.currentTimeMillis();
            try {
                hookLog();
            } catch (Throwable t) {
            }
            long t3 = System.currentTimeMillis();
            /* komo31: a round much later than WATCH_MS, and where the time went (CPU or a call that blocked) */
            if (t3 - t0 > WATCH_MS + LATE_MS && late < LATE_LINES) {
                ++late;
                log("watcher: a round took " + (t3 - t0) + " ms (waiting " + (t1 - t0) + ", watch " + (t2 - t1)
                        + ", hook log " + (t3 - t2) + "; " + late + " so far)");
            }
        }
    }

    /*
     * LOCK held. What is in the handler and the HUD caller right now: ours, or the navigation's own
     * (written down as the reference, and replaced by ours while the phone guides and Audi does not).
     */
    static void watch() throws Throwable {
        if (komoOn()) {
            hookCluster();
        } else if (clusterProxy != null) {
            unhookCluster();
        }
        phoneWatch();
        /*
         * komo27: Audi's navigation started or stopped while the phone guides. Nothing at the phone changes
         * then, so the watcher sends the new state: the box and the head-up display go to Audi, or the phone's
         * turn comes back with "guidance runs" for the HUD handler (Audi's end took it away there).
         */
        boolean audiNow = truth(ext, "rgActive");
        if (!audiNow && audiGuided && rgStatus == 1 && !phoneGone && !new File(BAP_GATE_OFF).exists()) {
            bapReplay("watch: Audi's navigation stopped");
        }
        if (audiNow != audiGuided && rgStatus == 1 && mainElement >= 0 && !phoneGone) {
            push("watch: Audi's navigation " + (audiNow ? "started" : "stopped"));
        }
        aaArrival();
        TurnBoxSetting.syncAaCardNow(System.currentTimeMillis());
        TurnAnimation.laneWatch("watch");   /* lanediag1: lanes outside the animation, log only */
        if (holdUntil != 0L && holdEnd() != null) {
            push("watch");                  /* the roundabout hold ran out with nothing new from the phone */
        }
        if (followFlag("watch")) {
            tick();
            beat = 0;
        } else if (followState > 0 && ++beat >= BEAT_ROUNDS) {
            tickBox = boxIn(followState);
            /*
             * The hook acts only inside a setRouteInfo call: there it wakes a render engine that sleeps under
             * the follow scene and shows the scene again when the frame went away. A parked car sends none for
             * a long time, so the watcher sends the current pair every few seconds while the phone guides.
             */
            beat = 0;
            tick();
        }
        showBox("watch");
        watchBox();
        int level = readLevel();
        if (styleHandler != null && (level > 0 || audiNow || rgStatus != 1 || phoneGone)) {
            styleBack(level > 0 ? "the cockpit menu switched it on" : audiNow ? "Audi's navigation guides"
                    : "the phone's guidance ended");
        }
        if (level == 0) {
            /*
             * The head-up display was switched off in the cockpit menu while ours was on it: hand it back now,
             * not with the phone's next call (tester-02, S6, 2026-12-14: 9 s later; a parked car sends nothing).
             */
            Object h0 = sentActive ? findHandler() : null;
            if (h0 != null) {
                /*
                 * hudaus2: the picture first, the handler's guidance flag a watcher round later. With both at
                 * once tester-02's display kept the last arrow and street until the next turn (2026-12-15).
                 */
                holdRg = true;
                try {
                    send(h0, 0, false, truth(ext, "rgActive"), "watch: head-up display switched off");
                } finally {
                    holdRg = false;
                }
                rgLater = truth(ext, "rgActive") ? null : h0;
                if (rgLater != null) {
                    styleOff(h0);
                }
                offAt = System.currentTimeMillis();
                offLines = 0;
            } else if (rgLater != null && System.currentTimeMillis() - offAt >= RG_LATER_MS) {
                Object h1 = rgLater;
                rgLater = null;
                try {
                    call(h1, "updateRgActive", new Class[] { Boolean.TYPE }, new Object[] { Boolean.FALSE });
                    log("head-up display off: the handler's guidance flag off now, "
                            + (System.currentTimeMillis() - offAt) + " ms after the picture; " + handlerState(h1));
                } catch (Throwable t) {
                    note("head-up display off: updateRgActive(false) failed: " + t);
                }
            }
            offLook(h0 != null ? h0 : findHandler());
            return;
        }
        offAt = 0L;
        rgLater = null;
        Object h = findHandler();
        if (h == null) {
            return;
        }
        boolean audi = truth(ext, "rgActive");
        boolean ours = sentActive && rgStatus == 1 && mainElement >= 0;
        Object cur = field(h, "routeInfoElements");
        boolean pairOurs = cur == ourPair;
        Object c = hudCaller;
        long d = -1L;
        int u = 255;
        boolean v = false;
        String s = "";
        boolean textOurs = true;
        if (c != null) {
            d = ((Number) field(c, "distanceToNextManeuver")).longValue();
            u = ((Number) field(c, "distanceToNextManeuverUnit")).intValue();
            v = truth(c, "distanceToNextManeuverValidity");
            s = str(field(c, "turnToInfo"));
            textOurs = textSent && d == textValue && u == textUnit && v == textValid && s.equals(textRoad);
        }
        boolean again = ours && !audi && holdUntil == 0L;     /* while a roundabout is held, the pair is the old one */
        if (!pairOurs) {
            if (again) {
                ++replaced;
                if (replaced == 1 || replaced % 20 == 0) {
                    log("the navigation replaced our pair (" + replaced + " times so far) with " + describePair(cur, true)
                            + "; sending ours again");
                }
            } else {
                record(0, "navigation's pair" + (audi ? " (Audi guidance active)" : ""),
                        describePair(cur, false), describePair(cur, true));
            }
        }
        if (!textOurs) {
            if (again && textSent) {
                ++textReplaced;
                if (textReplaced == 1 || textReplaced % 20 == 0) {
                    log("the navigation replaced our text (" + textReplaced + " times so far) with distance " + d + " unit "
                            + u + " valid " + v + ", street \"" + s + "\"; sending ours again");
                }
            } else {
                String shape = "unit " + u + " valid " + v + ", turn to \"" + s + "\" sign \"" + str(field(c, "signPost"))
                        + "\", current street \"" + str(field(c, "currentStreet")) + "\", city \""
                        + str(field(c, "cityName")) + "\", rgMode " + field(c, "rgMode") + ", view enabled "
                        + field(c, "komoEnabled") + " visible " + field(c, "komoVisible") + "; navigation: rgActive " + audi
                        + " showBargraph " + truth(ext, "showBargraph") + " turnToStreetValid "
                        + truth(ext, "turnToStreetValid");
                record(1, "navigation's text" + (audi ? " (Audi guidance active)" : ""), shape, "distance " + d + " " + shape);
            }
        }
        if (again) {
            if (!pairOurs) {
                send(h, level, true, false, "watch");   /* sends the text as well; again means Audi does not guide */
            } else if (!textOurs) {
                text(true);
            }
        }
    }

    private static void record(int k, String label, String shape, String full) {
        long now = System.currentTimeMillis();
        synchronized (REC) {
            boolean kind = !shape.equals(recShape[k]);
            if (!kind && (full.equals(recFull[k]) || now - recTime[k] < QUIET_MS)) {
                return;
            }
            recShape[k] = shape;
            recFull[k] = full;
            recTime[k] = now;
        }
        log(label + ": " + full);
    }

    private static boolean truth(Object o, String name) {
        try {
            return o != null && Boolean.TRUE.equals(field(o, name));
        } catch (Throwable t) {
            return false;
        }
    }

    private static String str(Object o) {
        return o != null ? o.toString() : "";
    }

    private static String describePair(Object o, boolean full) {
        if (o == null) {
            return "null";
        }
        if (!(o instanceof Object[])) {
            return o.toString();
        }
        Object[] a = (Object[]) o;
        StringBuffer b = new StringBuffer();
        b.append(a.length).append(" element(s)");
        for (int i = 0; i < a.length; ++i) {
            b.append(" [").append(i).append("] ").append(describe(a[i], full));
        }
        return b.toString();
    }

    /* Every public field that is set; without the fields that count down when full is false. */
    private static String describe(Object e, boolean full) {
        if (e == null) {
            return "null";
        }
        StringBuffer b = new StringBuffer("{");
        try {
            Field[] f = e.getClass().getFields();
            for (int i = 0; i < f.length; ++i) {
                if (Modifier.isStatic(f[i].getModifiers())) {
                    continue;
                }
                String n = f[i].getName();
                if (!full && counts(n)) {
                    continue;
                }
                String s = show(f[i].get(e));
                if (s == null) {
                    continue;
                }
                if (b.length() > 1) {
                    b.append(", ");
                }
                b.append(n).append('=').append(s);
            }
        } catch (Throwable t) {
            b.append(" unreadable: ").append(t);
        }
        return b.append('}').toString();
    }

    private static boolean counts(String n) {
        return n.equals("distance") || n.equals("distanceToElement") || n.equals("distanceToManeuver")
                || n.equals("estimatedTimeToElement") || n.equals("estimatedTimeToManeuver")
                || n.equals("etaHours") || n.equals("etaMinutes")
                || n.equals("trafficDelayMinutes") || n.equals("trafficDelayText");
    }

    private static String show(Object v) {
        if (v == null) {
            return null;
        }
        if (v instanceof String) {
            return ((String) v).length() == 0 ? null : "\"" + v + "\"";
        }
        if (v instanceof Number) {
            return ((Number) v).longValue() == 0L ? null : v.toString();
        }
        if (v instanceof Boolean) {
            return ((Boolean) v).booleanValue() ? "true" : null;
        }
        if (v instanceof int[]) {
            int[] a = (int[]) v;
            if (a.length == 0) {
                return null;
            }
            StringBuffer b = new StringBuffer("[");
            for (int i = 0; i < a.length; ++i) {
                b.append(i > 0 ? "," : "").append(a[i]);
            }
            return b.append(']').toString();
        }
        if (v instanceof Object[]) {
            Object[] a = (Object[]) v;
            if (a.length == 0) {
                return null;
            }
            StringBuffer b = new StringBuffer("[");
            for (int i = 0; i < a.length; ++i) {
                b.append(i > 0 ? "," : "");
                b.append(a[i] instanceof String ? "\"" + a[i] + "\"" : describe(a[i], true));
            }
            return b.append(']').toString();
        }
        String d = describe(v, true);
        return "{}".equals(d) ? null : d;
    }

    private static String handlerState(Object h) {
        try {
            return "view service " + (field(h, "dsiKOMOView") != null ? "set" : "MISSING")
                    + ", hudSetting " + field(h, "hudSetting")
                    + ", gfxAvailable " + field(h, "gfxAvailable")
                    + ", komoViewEnabled " + field(h, "komoViewEnabled")
                    + ", komoViewVisible " + field(h, "komoViewVisible")
                    + ", rgActive " + field(h, "rgActive")
                    + ", data rate " + field(h, "currentDataRate") + " (asked " + field(h, "requestedDataRate") + ")";
        } catch (Throwable t) {
            return "state not readable: " + t;
        }
    }

    /*
     * hudaus2, a look only: what the head-up display's handler and text path hold right after the cockpit
     * menu switched it off, 2 s and 10 s later. tester-02 (S6, P2873, 2026-12-15, dev13): with the display
     * off it still showed a street name, the speed limit stayed moved to the right, and the street changed
     * while driving. Ours is cleared at once (distance -1, street ""); the navigation sends its current
     * street to the same caller at any time (updateCurrentStreet, stock). This shows which of them it is.
     */
    private static void offLook(Object h) {
        if (offAt == 0L || offLines >= 3) {
            return;
        }
        long age = System.currentTimeMillis() - offAt;
        if (offLines == 1 && age < 2000L || offLines == 2 && age < 10000L) {
            return;
        }
        ++offLines;
        Object c = hudCaller;
        String t = "no HUD caller";
        if (c != null) {
            t = "distance " + opt(c, "distanceToNextManeuver") + " unit " + opt(c, "distanceToNextManeuverUnit")
                    + " valid " + opt(c, "distanceToNextManeuverValidity") + ", turn to \"" + str(opt(c, "turnToInfo"))
                    + "\" sign \"" + str(opt(c, "signPost")) + "\", current street \"" + str(opt(c, "currentStreet"))
                    + "\", rgMode " + opt(c, "rgMode") + ", view enabled " + opt(c, "komoEnabled") + " visible "
                    + opt(c, "komoVisible");
        }
        String p = "no handler";
        if (h != null) {
            try {
                p = describePair(field(h, "routeInfoElements"), true) + "; " + handlerState(h);
            } catch (Throwable x) {
                p = "pair not readable: " + x;
            }
        }
        log("head-up display off, " + age + " ms after: text path " + t + "; handler " + p
                + "; navigation rgActive " + truth(ext, "rgActive") + " turnToStreetValid " + truth(ext, "turnToStreetValid"));
    }

    /*
     * hudaus3. With the cockpit menu's Head-up Display off while the phone guides and Audi's navigation
     * does not, the display's navigation goes off as with Audi's own setting: the handler's view gets style
     * 255, which MOSTHUDKDKHandler.onHudSettingChanged() sends for hudSetting 0 (5 for 2, 6 for 1).
     * tester-02 (S6, P2873, 2026-12-16, dev20): with the handler left at style 5 the display kept Audi's
     * current street (the navigation sends it to the text path at all times, the log showed "turn to \"\""
     * and the current street) and the speed limit moved to the right; without a route, and with Audi's
     * navigation switched off on the display, nothing of that shows (his video). updateRgActive() only
     * stores a field.
     */
    private static void styleOff(Object h) {
        try {
            Object v = field(h, "dsiKOMOView");
            if (v == null) {
                log("head-up display off: no view service, its navigation style left alone");
                return;
            }
            call(v, "setKomoViewStyle", new Class[] { Integer.TYPE }, new Object[] { new Integer(255) });
            styleHandler = h;
            log("head-up display off: its navigation style set to 255, as Audi's own setting \"off\" ("
                    + handlerState(h) + ")");
        } catch (Throwable t) {
            note("head-up display off: setKomoViewStyle(255) failed: " + t);
        }
    }

    /* hudaus3: the style the driver's setting asks for again (the handler's own getKomoViewStyle()) */
    private static void styleBack(String why) {
        Object h = styleHandler;
        styleHandler = null;
        try {
            Object st = callDeclared(h, "getKomoViewStyle");
            Object v = field(h, "dsiKOMOView");
            if (v != null && st instanceof Integer) {
                call(v, "setKomoViewStyle", new Class[] { Integer.TYPE }, new Object[] { st });
            }
            log("head-up display: its navigation style back to " + st + " (" + why + ")");
        } catch (Throwable t) {
            note("head-up display: setting the navigation style back failed: " + t);
        }
    }

    /* a field that tells something extra: "?" where a build does not have it */
    private static Object opt(Object o, String name) {
        try {
            return field(o, name);
        } catch (Throwable t) {
            return "?";
        }
    }

    private static Object field(Object o, String name) throws Exception {
        for (Class c = o.getClass(); c != null; c = c.getSuperclass()) {
            Field f;
            try {
                f = c.getDeclaredField(name);
            } catch (NoSuchFieldException e) {
                continue;
            }
            f.setAccessible(true);
            return f.get(o);
        }
        throw new NoSuchFieldException(name);
    }

    private static void setField(Object o, String name, Object value) throws Exception {
        for (Class c = o.getClass(); c != null; c = c.getSuperclass()) {
            Field f;
            try {
                f = c.getDeclaredField(name);
            } catch (NoSuchFieldException e) {
                continue;
            }
            f.setAccessible(true);
            f.set(o, value);
            return;
        }
        throw new NoSuchFieldException(name);
    }

    private static Object call(Object o, String name, Class[] types, Object[] args) throws Throwable {
        Method m = o.getClass().getMethod(name, types);
        m.setAccessible(true);
        try {
            return m.invoke(o, args);
        } catch (InvocationTargetException e) {
            throw e.getTargetException();
        }
    }

    /*
     * 0 = off (no marker), 1 = main arrow, 2 = with side streets; an empty marker counts as 1. The cockpit
     * menu's row "Head-up Display" could switch it off while the marker was there; since komo34 there is no such
     * row (ModSettings.on answers "installed" for it), so the hudaus code below runs no more.
     */
    private static int readLevel() {
        FileInputStream in = null;
        try {
            if (!ModSettings.on(ModSettings.HUD, true)) {
                return 0;
            }
            File f = new File(MARKER);
            if (!f.exists()) {
                return 0;
            }
            in = new FileInputStream(f);
            int c = in.read();
            return c == '2' ? 2 : (c == '0' ? 0 : 1);
        } catch (Throwable t) {
            return 0;
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable t) {
                }
            }
        }
    }

    private static void note(String text) {
        synchronized (HudTurnFeed.class) {
            if (text.equals(lastNote)) {
                return;
            }
            lastNote = text;
        }
        log(text);
    }

    /**
     * The hook's log is in RAM and gone with the next start; its new lines are
     * copied into this log, which the ModKit takes to the card. Whole lines
     * only, at most 4096 bytes per round (the hook stops after 400 lines).
     */
    static void hookLog() {
        File f = new File(HOOK_LOG);
        long len = f.length();
        if (len < hookLogAt) {
            hookLogAt = 0;
        }
        if (len == hookLogAt) {
            return;
        }
        FileInputStream in = null;
        try {
            in = new FileInputStream(f);
            long skipped = 0;
            while (skipped < hookLogAt) {
                long n = in.skip(hookLogAt - skipped);
                if (n <= 0) {
                    return;
                }
                skipped += n;
            }
            byte[] buf = new byte[(int) Math.min(len - hookLogAt, 4096L)];
            int got = 0;
            while (got < buf.length) {
                int n = in.read(buf, got, buf.length - got);
                if (n < 0) {
                    break;
                }
                got += n;
            }
            int end = got;
            while (end > 0 && buf[end - 1] != '\n') {
                end--;
            }
            if (end == 0) {
                if (got == 4096) {
                    hookLogAt += got;   // one line longer than the buffer: not ours, skip it
                }
                return;
            }
            hookLogAt += end;
            String text = new String(buf, 0, end);
            int from = 0;
            while (from < text.length()) {
                int nl = text.indexOf('\n', from);
                if (nl < 0) {
                    break;
                }
                if (nl > from) {
                    log("navigation hook: " + text.substring(from, nl));
                }
                from = nl + 1;
            }
        } catch (Throwable t) {
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable t) {
                }
            }
        }
    }

    /* lines handed over by a thread that must not wait for the log file (later) */
    private static final java.util.Vector NOTES = new java.util.Vector();
    private static Thread noteWriter;

    /**
     * Writes a line to the log from a thread of its own, with the time of the call. For callers that
     * must not wait for the file. Never throws; without the thread the line is written at once.
     */
    static void later(String line) {
        String text;
        try {
            text = System.currentTimeMillis() / 1000L + " s  " + line + "\n";
        } catch (Throwable t) {
            return;
        }
        try {
            synchronized (NOTES) {
                if (noteWriter == null) {
                    Thread w = new Thread("hud-feed notes") {
                        public void run() {
                            for (;;) {
                                String next;
                                synchronized (NOTES) {
                                    while (NOTES.isEmpty()) {
                                        try {
                                            NOTES.wait();
                                        } catch (InterruptedException e) {
                                        }
                                    }
                                    next = (String) NOTES.elementAt(0);
                                    NOTES.removeElementAt(0);
                                }
                                write(next);
                            }
                        }
                    };
                    w.setDaemon(true);
                    w.start();
                    noteWriter = w;
                }
                NOTES.addElement(text);
                NOTES.notifyAll();
            }
        } catch (Throwable t) {
            write(text);
        }
    }

    /* package: TurnAnimation writes to the same log */
    static void log(String line) {
        write(System.currentTimeMillis() / 1000L + " s  " + line + "\n");
    }

    private static void write(String text) {
        synchronized (HudTurnFeed.class) {
            String path = new File(LOG_DIR).isDirectory() ? LOG_MAIN : LOG_TMP;
            FileOutputStream out = null;
            try {
                File f = new File(path);
                if (f.length() > LOG_LIMIT) {
                    File old = new File(path + ".old");
                    old.delete();
                    f.renameTo(old);
                }
                out = new FileOutputStream(path, true);
                out.write(text.getBytes());
            } catch (Throwable t) {
            } finally {
                if (out != null) {
                    try {
                        out.close();
                    } catch (Throwable t) {
                    }
                }
            }
        }
    }
}
