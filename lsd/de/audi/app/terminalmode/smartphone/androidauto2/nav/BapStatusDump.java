/*
 * BapStatusDump - diagnostic for CarPlay calls in the cockpit: writes what the HMI last sent the
 * cockpit on every BAP property function of the cockpit modules, once at the start and then each
 * change.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. With tel3 (A6, 30.11.2026) all three phones showed the cockpit exactly the connection types
 * and phone states they have without CarPlay, and the phone tab still showed Audi's CarPlay note. So
 * the note hangs on another value. This writes all of them, so the log shows what changes when
 * CarPlay comes up.
 *
 * How. From a phone module it takes the cockpit BAP application (field bapApplication) and its
 * modules (getModules().getBackingMap()), leaving out navigation and audio (CombiModuleNavi,
 * CombiModuleAudio; they change all the time). From each module's function registration it takes the list allProperties (generated
 * classes, P2711), and from each property the last status (isLastStatusAvailable,
 * getLastStatusReference). A status is written as its fields, one level of nested objects deep;
 * strings only as their length, arrays only as their size, so no names or numbers reach the log.
 * Everything by reflection; a part that fails is left out.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.lang.reflect.Field;
import java.lang.reflect.Modifier;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Map;

final class BapStatusDump {
    /** Longest line written for one function. */
    static final int MAX_LINE = 1500;

    /** {label, property} for every property function found. */
    private final List properties = new ArrayList();
    /** label -> last description written. */
    private final Map last = new HashMap();

    /** Finds all cockpit modules next to one phone module and their property functions. */
    String setUp(Object phoneModule) {
        properties.clear();
        StringBuffer names = new StringBuffer();
        List modules = modules(phoneModule);
        for (int i = 0; i < modules.size(); i++) {
            Object m = modules.get(i);
            String lsg = shortName(m);
            List props = propertiesOf(m);
            for (int k = 0; k < props.size(); k++) {
                Object p = props.get(k);
                properties.add(new Object[] { lsg + "/" + functionName(p), p });
            }
            if (names.length() > 0) {
                names.append(", ");
            }
            names.append(lsg).append(" (").append(props.size()).append(')');
        }
        return names.toString();
    }

    int size() {
        return properties.size();
    }

    /** Lines for every function whose status changed since the last call (all on the first call). */
    List changes() {
        List out = new ArrayList();
        for (int i = 0; i < properties.size(); i++) {
            Object[] e = (Object[]) properties.get(i);
            String label = (String) e[0];
            String now;
            try {
                now = describe(lastStatus(e[1]), 2);
            } catch (Throwable t) {
                if (t instanceof java.lang.reflect.InvocationTargetException
                        && ((java.lang.reflect.InvocationTargetException) t).getTargetException() != null) {
                    t = ((java.lang.reflect.InvocationTargetException) t).getTargetException();
                }
                now = "? " + t.getClass().getName();
            }
            if (!now.equals(last.get(label))) {
                last.put(label, now);
                String line = "bap " + label + ": " + now;
                out.add(line.length() > MAX_LINE ? line.substring(0, MAX_LINE) + " .." : line);
            }
        }
        return out;
    }

    static List modules(Object phoneModule) {
        List out = new ArrayList();
        try {
            Object app = CarPlayPhoneProbe.fieldOf(phoneModule, "bapApplication");
            Object gmap = app.getClass().getMethod("getModules", new Class[0]).invoke(app, new Object[0]);
            Map map = (Map) gmap.getClass().getMethod("getBackingMap", new Class[0]).invoke(gmap, new Object[0]);
            for (Iterator it = map.values().iterator(); it.hasNext();) {
                Object m = it.next();
                String cls = m == null ? "" : m.getClass().getName();
                String simple = cls.substring(cls.lastIndexOf('.') + 1);
                if (m != null && simple.indexOf("Navi") < 0 && simple.indexOf("Audio") < 0) {
                    out.add(m);
                }
            }
        } catch (Throwable t) {
        }
        if (out.isEmpty() && phoneModule != null) {
            out.add(phoneModule);
        }
        return out;
    }

    static List propertiesOf(Object module) {
        try {
            Object reg = module.getClass().getMethod("getFunctionRegistration", new Class[0]).invoke(module, new Object[0]);
            Object list = CarPlayPhoneProbe.fieldOf(reg, "allProperties");
            if (list instanceof List) {
                return new ArrayList((List) list);
            }
        } catch (Throwable t) {
        }
        return new ArrayList();
    }

    static String shortName(Object module) {
        try {
            String d = String.valueOf(module.getClass().getMethod("getLSGDescription", new Class[0]).invoke(module, new Object[0]));
            int sp = d.indexOf(' ');
            return sp > 0 ? d.substring(0, sp) + d.substring(sp).replace(' ', '_') : d;
        } catch (Throwable t) {
            return module.getClass().getName();
        }
    }

    static String functionName(Object property) {
        String id = "?";
        try {
            id = String.valueOf(property.getClass().getMethod("getFctID", new Class[0]).invoke(property, new Object[0]));
        } catch (Throwable t) {
        }
        try {
            Object d = property.getClass().getMethod("getFctIDDescription", new Class[0]).invoke(property, new Object[0]);
            if (d != null) {
                return id + " " + d;
            }
        } catch (Throwable t) {
        }
        return id;
    }

    static Object lastStatus(Object property) throws Exception {
        Object available = property.getClass().getMethod("isLastStatusAvailable", new Class[0]).invoke(property, new Object[0]);
        if (!Boolean.TRUE.equals(available)) {
            return null;
        }
        return property.getClass().getMethod("getLastStatusReference", new Class[0]).invoke(property, new Object[0]);
    }

    /** A value without names or numbers: fields of objects, strings as length, arrays as size. */
    static String describe(Object o, int depth) {
        if (o == null) {
            return "-";
        }
        if (o instanceof Number || o instanceof Boolean || o instanceof Character) {
            return String.valueOf(o);
        }
        if (o instanceof String) {
            return "str" + ((String) o).length();
        }
        Class c = o.getClass();
        if (c.isArray()) {
            return "[" + java.lang.reflect.Array.getLength(o) + "]";
        }
        String simple = c.getName().substring(c.getName().lastIndexOf('.') + 1);
        if (depth <= 0) {
            return simple;
        }
        StringBuffer b = new StringBuffer(depth == 2 ? simple + " " : "{");
        boolean first = true;
        for (Class k = c; k != null && !k.getName().startsWith("java."); k = k.getSuperclass()) {
            Field[] fs = k.getDeclaredFields();
            for (int i = 0; i < fs.length; i++) {
                if (Modifier.isStatic(fs[i].getModifiers())) {
                    continue;
                }
                Object v;
                try {
                    fs[i].setAccessible(true);
                    v = fs[i].get(o);
                } catch (Throwable t) {
                    v = "?";
                }
                if (!first) {
                    b.append(' ');
                }
                first = false;
                b.append(fs[i].getName()).append('=').append(describe(v, depth - 1));
            }
        }
        if (depth != 2) {
            b.append('}');
        }
        return b.toString();
    }
}
