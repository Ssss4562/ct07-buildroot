package ct07;

import android.app.Activity;
import android.app.Application;
import android.app.Fragment;
import android.content.ComponentName;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.ApplicationInfo;
import android.content.res.AssetManager;
import android.content.res.Resources;
import android.content.res.XmlResourceParser;
import org.xmlpull.v1.XmlPullParser;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.os.Build;
import android.os.Bundle;
import android.os.Looper;
import android.util.SparseArray;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.os.SystemClock;
import java.io.DataInputStream;
import android.view.View;
import android.view.ViewConfiguration;
import java.lang.reflect.Field;
import java.lang.reflect.Method;

// API 23 only. One fullscreen, programmatically constructed View, no system_server.
@SuppressWarnings({"deprecation", "unchecked"})
public final class Entry {
    private static native boolean init();
    private static native boolean frame(Bitmap bitmap);
    private static final String NS = "http://schemas.android.com/apk/res/android";

    // Read the binary manifest directly. Only a single MAIN/LAUNCHER activity is supported.
    private static ComponentName launcher(AssetManager assets) throws Exception {
        int cookie = (Integer)AssetManager.class.getMethod("addAssetPath", String.class)
                         .invoke(assets, "/demo.apk");
        if (cookie == 0)
            throw new IllegalArgumentException("Invalid APK");
        XmlResourceParser xml = assets.openXmlResourceParser(cookie, "AndroidManifest.xml");
        try {
            String pkg = null, activity = null;
            boolean main = false, launcher = false, filter = false;
            for (int type; (type = xml.next()) != XmlPullParser.END_DOCUMENT;) {
                String tag = xml.getName();
                if (type == XmlPullParser.START_TAG) {
                    String name = xml.getAttributeValue(NS, "name");
                    if ("manifest".equals(tag))
                        pkg = xml.getAttributeValue(null, "package");
                    if ("activity".equals(tag))
                        activity = name;
                    if ("intent-filter".equals(tag)) {
                        filter = true;
                        main = launcher = false;
                    }
                    if (filter && "action".equals(tag) && Intent.ACTION_MAIN.equals(name))
                        main = true;
                    if (filter && "category".equals(tag) && Intent.CATEGORY_LAUNCHER.equals(name))
                        launcher = true;
                } else if (type == XmlPullParser.END_TAG) {
                    if ("activity".equals(tag))
                        activity = null;
                    if ("intent-filter".equals(tag)) {
                        filter = false;
                        if (pkg != null && activity != null && main && launcher) {
                            if (activity.startsWith("."))
                                activity = pkg + activity;
                            else if (!activity.contains("."))
                                activity = pkg + "." + activity;
                            return new ComponentName(pkg, activity);
                        }
                    }
                }
            }
        } finally {
            xml.close();
        }
        throw new IllegalArgumentException("No launcher activity");
    }

    private static Field field(Class<?> owner, String name) throws Exception {
        Field f = owner.getDeclaredField(name);
        f.setAccessible(true);
        return f;
    }
    static final class Base extends ContextWrapper {
        final ApplicationInfo info = new ApplicationInfo();
        final Resources resources;
        final Resources.Theme theme;
        Base(String pkg, AssetManager assets) {
            super(null);
            Resources stock = Resources.getSystem();
            resources = new Resources(assets, stock.getDisplayMetrics(), stock.getConfiguration());
            theme = resources.newTheme();
            info.targetSdkVersion = 23;
            info.packageName = pkg;
            info.sourceDir = "/demo.apk";
        }
        public Resources getResources() { return resources; }
        public Resources.Theme getTheme() { return theme; }
        public AssetManager getAssets() { return resources.getAssets(); }
        public String getPackageName() { return info.packageName; }
        public ApplicationInfo getApplicationInfo() { return info; }
        public Object getSystemService(String key) { return null; }
        public ClassLoader getClassLoader() { return Entry.class.getClassLoader(); }
        public Context getApplicationContext() { return this; }
    }

    private static Screen attach(Activity app, Base base, ComponentName name) throws Exception {
        Application application = new Application();
        field(ContextWrapper.class, "mBase").set(application, base);
        field(ContextWrapper.class, "mBase").set(app, base);
        field(Activity.class, "mApplication").set(app, application);
        field(Activity.class, "mIntent")
            .set(app, new Intent(Intent.ACTION_MAIN).setComponent(name));
        field(Activity.class, "mActivityInfo").set(app, new ActivityInfo());
        field(Activity.class, "mComponent").set(app, name);

        // WindowManager is absent. Install a fixed configuration for this display density.
        SparseArray<ViewConfiguration> configs =
            (SparseArray<ViewConfiguration>)field(ViewConfiguration.class, "sConfigurations")
                .get(null);
        configs.put((int)(100 * base.resources.getDisplayMetrics().density),
                    new ViewConfiguration());
        Object fragments = field(Activity.class, "mFragments").get(app);
        fragments.getClass()
            .getMethod("attachHost", Fragment.class)
            .invoke(fragments, new Object[] {null});
        Screen screen = new Screen(app);
        field(Activity.class, "mWindow").set(app, screen);
        Method create = Activity.class.getDeclaredMethod("onCreate", Bundle.class);
        create.setAccessible(true);
        create.invoke(app, new Object[] {null});
        View root = screen.content;
        root.measure(View.MeasureSpec.makeMeasureSpec(240, View.MeasureSpec.EXACTLY),
                     View.MeasureSpec.makeMeasureSpec(320, View.MeasureSpec.EXACTLY));
        // Seed the detached view bounds before layout to avoid an accessibility service lookup.
        field(View.class, "mRight").setInt(root, 240);
        field(View.class, "mBottom").setInt(root, 320);
        root.layout(0, 0, 240, 320);
        return screen;
    }

    private static int key(int c) {
        if (c >= '0' && c <= '9')
            return KeyEvent.KEYCODE_0 + c - '0';
        switch (c) {
        case 'L':
            return KeyEvent.KEYCODE_DPAD_LEFT;
        case 'R':
            return KeyEvent.KEYCODE_DPAD_RIGHT;
        case 'U':
            return KeyEvent.KEYCODE_DPAD_UP;
        case 'D':
            return KeyEvent.KEYCODE_DPAD_DOWN;
        case 'r':
            return KeyEvent.KEYCODE_DEL;
        case '*':
            return KeyEvent.KEYCODE_STAR;
        case '#':
            return KeyEvent.KEYCODE_POUND;
        case 'o':
            return KeyEvent.KEYCODE_DPAD_CENTER;
        case 'l':
            return KeyEvent.KEYCODE_SOFT_LEFT;
        case 'g':
            return KeyEvent.KEYCODE_CALL;
        default:
            return KeyEvent.KEYCODE_UNKNOWN;
        }
    }
    private static volatile Runnable repaint;
    public static void redraw() {
        Runnable callback = repaint;
        if (callback != null)
            callback.run();
    }
    public static void main(String[] args) throws Exception {
        System.loadLibrary("ct07");
        if (!init() || Build.VERSION.SDK_INT != 23)
            throw new IllegalStateException("Android API 23 required");
        Looper.prepareMainLooper();
        AssetManager assets = AssetManager.class.newInstance();
        ComponentName name = launcher(assets);
        Activity app = Class.forName(name.getClassName()).asSubclass(Activity.class).newInstance();
        View root = attach(app, new Base(name.getPackageName(), assets), name).content;
        Bitmap image = Bitmap.createBitmap(240, 320, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(image);
        repaint = new Runnable() {
            public synchronized void run() {
                root.draw(canvas);
                if (!frame(image))
                    throw new IllegalStateException("frame output");
            }
        };
        redraw();
        DataInputStream input = new DataInputStream(System.in);
        long downTime = 0;
        for (int c; (c = input.read()) >= 0;) {
            boolean changed;
            if (c == 255) {
                int action = input.readUnsignedByte();
                int x = input.readUnsignedByte(), y = input.readUnsignedShort();
                if (action > MotionEvent.ACTION_CANCEL || x >= 240 || y >= 320)
                    throw new IllegalArgumentException("Invalid pointer packet");
                long now = SystemClock.uptimeMillis();
                if (action == MotionEvent.ACTION_DOWN)
                    downTime = now;
                MotionEvent event = MotionEvent.obtain(downTime, now, action, x, y, 0);
                try {
                    changed = root.dispatchTouchEvent(event);
                } finally {
                    event.recycle();
                }
            } else {
                int code = key(c & 127);
                if (code == KeyEvent.KEYCODE_UNKNOWN)
                    continue;
                int action = (c & 128) != 0 ? KeyEvent.ACTION_UP : KeyEvent.ACTION_DOWN;
                changed = app.dispatchKeyEvent(new KeyEvent(action, code));
            }
            if (changed)
                redraw();
        }
    }
}
