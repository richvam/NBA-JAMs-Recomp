// R7.2: ROMs on Android. The app's activity is SDL's, plus the system file picker: "Add ROMs"
// (one or more files) and "Add a ROM folder" (a whole folder, with its subfolders). What is
// chosen is copied into the app's roms folder; no storage permission is needed, because
// the picker grants access to exactly what the user chose. The native side is told how
// many files were copied and scans for games again (src/app/main.cpp, nativeRomsImported).
package io.github.richvam.nbajam;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.ConnectivityManager;
import android.net.LinkProperties;
import android.net.Network;
import android.net.RouteInfo;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

public class NBAJamActivity extends SDLActivity {
    private static final int PICK_FILES = 0x4e41, PICK_FOLDER = 0x4e42, PICK_REPLAY = 0x4e43;
    private static String sRomsDir;
    private int mCopied, mFailed;

    public static native void nativeRomsImported(int copied, int failed);
    public static native void nativeReplayPicked(String path);
    // D2: the panel's surface (null when it goes) and its touches; kind 0 down, 1 move, 2 up
    public static native void nativePanelSurface(android.view.Surface s, int w, int h);
    public static native void nativePanelTouch(int kind, int id, float x, float y);

    // Online play: Wi-Fi drops broadcast packets (the home-network search) unless the app
    // holds a multicast lock; it is held while the app runs
    private WifiManager.MulticastLock mMulticast;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        mDual = new DualScreen(this);
        try {
            WifiManager wm = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
            if (wm != null) {
                mMulticast = wm.createMulticastLock("nbajam-lan");
                mMulticast.setReferenceCounted(false);
                mMulticast.acquire();
            }
        } catch (Exception e) {
            // no Wi-Fi: the search still works on other networks where the system allows it
        }
    }

    // D1: the second screen (docs/DUALSCREEN.md)
    private DualScreen mDual;
    private static volatile int sDualMode = -1;   // set by native code before the activity has one

    // called from native code (any thread) when the setting is read or changed:
    // 0 automatic, 1 the game on the screen the app opened on, 2 on the other screen, 3 one screen only
    public static void setDualScreen(int mode) {
        sDualMode = mode;
        final SDLActivity a = mSingleton;
        if (!(a instanceof NBAJamActivity)) return;
        a.runOnUiThread(() -> { if (((NBAJamActivity) a).mDual != null) ((NBAJamActivity) a).mDual.setMode(mode); });
    }

    // what the settings show about the screens, e.g. "Second screen: 1240 x 1080, in use"
    public static String dualScreenStatus() {
        final SDLActivity a = mSingleton;
        DualScreen d = a instanceof NBAJamActivity ? ((NBAJamActivity) a).mDual : null;
        return d == null ? "One screen" : d.status();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (mDual != null) mDual.resume();
    }

    @Override
    protected void onPause() {
        if (mDual != null) mDual.pause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        if (mDual != null) mDual.pause();
        if (mMulticast != null && mMulticast.isHeld()) mMulticast.release();
        super.onDestroy();
    }

    // The router (default gateway) as an IPv4 address in host order, or 0; NAT-PMP and PCP are
    // sent there. An app cannot read /proc/net/route on Android 10 and later.
    // Android's battery saver (R7.6): the picture is kept cheap while it is on
    public static boolean powerSaveMode() {
        try {
            Context c = getContext();
            android.os.PowerManager pm = c == null ? null : (android.os.PowerManager) c.getSystemService(Context.POWER_SERVICE);
            return pm != null && pm.isPowerSaveMode();
        } catch (Exception e) {
            return false;
        }
    }

    // R7.8: what the menus keep clear of, in pixels (left, top, right, bottom): a camera cut-out
    // inside the window, and a third of each rounded corner (enough for its curve to miss the
    // menu's corner)
    public static int[] safeInsets() {
        int[] r = new int[4];
        try {
            if (Build.VERSION.SDK_INT < 28 || !(getContext() instanceof android.app.Activity)) return r;
            android.view.View v = ((android.app.Activity) getContext()).getWindow().getDecorView();
            android.view.WindowInsets wi = v.getRootWindowInsets();
            if (wi == null) return r;
            android.view.DisplayCutout c = wi.getDisplayCutout();
            if (c != null) {
                r[0] = c.getSafeInsetLeft(); r[1] = c.getSafeInsetTop();
                r[2] = c.getSafeInsetRight(); r[3] = c.getSafeInsetBottom();
            }
            if (Build.VERSION.SDK_INT >= 31) {
                int[][] edges = { { android.view.RoundedCorner.POSITION_TOP_LEFT, 0, 1 }, { android.view.RoundedCorner.POSITION_TOP_RIGHT, 2, 1 },
                                  { android.view.RoundedCorner.POSITION_BOTTOM_RIGHT, 2, 3 }, { android.view.RoundedCorner.POSITION_BOTTOM_LEFT, 0, 3 } };
                for (int[] e : edges) {
                    android.view.RoundedCorner rc = wi.getRoundedCorner(e[0]);
                    if (rc == null) continue;
                    int d = rc.getRadius() * 3 / 10;
                    r[e[1]] = Math.max(r[e[1]], d);
                    r[e[2]] = Math.max(r[e[2]], d);
                }
            }
        } catch (Exception e) {
            // no insets known: the whole window
        }
        return r;
    }

    public static int defaultGateway() {
        try {
            Context c = getContext();
            if (c == null || Build.VERSION.SDK_INT < 23) return 0;
            ConnectivityManager cm = (ConnectivityManager) c.getSystemService(Context.CONNECTIVITY_SERVICE);
            Network n = cm == null ? null : cm.getActiveNetwork();
            LinkProperties lp = n == null ? null : cm.getLinkProperties(n);
            if (lp == null) return 0;
            for (RouteInfo r : lp.getRoutes()) {
                InetAddress g = r.getGateway();
                if (r.isDefaultRoute() && g instanceof Inet4Address) {
                    byte[] b = g.getAddress();
                    return (b[0] & 255) << 24 | (b[1] & 255) << 16 | (b[2] & 255) << 8 | (b[3] & 255);
                }
            }
        } catch (Exception e) {
            // no permission or no network
        }
        return 0;
    }

    // called from native code (any thread)
    public static void pickRoms(String romsDir, boolean folder) {
        sRomsDir = romsDir;
        final SDLActivity a = mSingleton;
        if (a == null) return;
        a.runOnUiThread(() -> {
            Intent i;
            if (folder) {
                i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            } else {
                i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            }
            try {
                a.startActivityForResult(i, folder ? PICK_FOLDER : PICK_FILES);
            } catch (Exception e) {
                nativeRomsImported(0, -1);   // no file picker on this device
            }
        });
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == PICK_REPLAY && result == RESULT_OK && data != null && data.getData() != null) importReplay(data.getData());
        if (request != PICK_FILES && request != PICK_FOLDER) return;
        if (result != RESULT_OK || data == null || sRomsDir == null) return;   // cancelled
        final ContentResolver cr = getContentResolver();
        final File roms = new File(sRomsDir);
        new Thread(() -> {
            mCopied = 0;
            mFailed = 0;
            roms.mkdirs();
            if (request == PICK_FOLDER) {
                Uri tree = data.getData();
                if (tree != null) copyTree(cr, tree, DocumentsContract.getTreeDocumentId(tree), roms, 0);
            } else if (data.getClipData() != null) {
                for (int k = 0; k < data.getClipData().getItemCount(); k++) {
                    Uri u = data.getClipData().getItemAt(k).getUri();
                    copyOne(cr, u, roms, displayName(cr, u));
                }
            } else if (data.getData() != null) {
                copyOne(cr, data.getData(), roms, displayName(cr, data.getData()));
            }
            nativeRomsImported(mCopied, mFailed);
        }).start();
    }

    // ------------------------------------------------------------------ N5.4: replays
    // Import: the system file picker; the file goes into the app's cache, and from there the
    // native side checks it and keeps it (as a file dropped on the window). The two strings
    // are not used (android_call in main.cpp passes two).
    public static void pickReplay(String a, String b) {
        final SDLActivity act = mSingleton;
        if (act == null) return;
        act.runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            try {
                act.startActivityForResult(i, PICK_REPLAY);
            } catch (Exception e) {
                android.widget.Toast.makeText(act, "This device has no file picker", android.widget.Toast.LENGTH_LONG).show();
            }
        });
    }

    private void importReplay(final Uri u) {
        final ContentResolver cr = getContentResolver();
        new Thread(() -> {
            File dir = new File(getCacheDir(), "import");
            dir.mkdirs();
            String name = safe(displayName(cr, u));
            if (!name.toLowerCase(java.util.Locale.ROOT).endsWith(".njr")) name += ".njr";
            File to = new File(dir, name);
            try (InputStream in = cr.openInputStream(u); OutputStream out = new FileOutputStream(to)) {
                if (in == null) throw new java.io.IOException("no stream");
                byte[] buf = new byte[1 << 16];
                long left = 65L << 20;                    // a little over the largest replay the program takes
                for (int n; left > 0 && (n = in.read(buf)) > 0; left -= n) out.write(buf, 0, n);
            } catch (Exception e) {
                to.delete();                              // the native side then says it cannot be read
            }
            nativeReplayPicked(to.getPath());
        }).start();
    }

    // Export: the system share sheet, with a copy of the file under a readable name
    public static void shareReplay(String path, String name) {
        final SDLActivity act = mSingleton;
        if (act == null) return;
        new Thread(() -> {
            File dir = new File(act.getCacheDir(), ReplayProvider.DIR);
            dir.mkdirs();
            File to = new File(dir, safe(name));
            try (InputStream in = new java.io.FileInputStream(path); OutputStream out = new FileOutputStream(to)) {
                byte[] buf = new byte[1 << 16];
                for (int n; (n = in.read(buf)) > 0;) out.write(buf, 0, n);
            } catch (Exception e) {
                return;
            }
            final Uri u = new Uri.Builder().scheme("content").authority(act.getPackageName() + ".replays").appendPath(to.getName()).build();
            act.runOnUiThread(() -> {
                Intent i = new Intent(Intent.ACTION_SEND);
                i.setType("application/octet-stream");
                i.putExtra(Intent.EXTRA_STREAM, u);
                i.setClipData(android.content.ClipData.newRawUri(to.getName(), u));
                i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                Intent c = Intent.createChooser(i, "Export the replay");
                c.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                try {
                    act.startActivity(c);
                } catch (Exception e) {
                    android.widget.Toast.makeText(act, "Nothing on this device can take the file", android.widget.Toast.LENGTH_LONG).show();
                }
            });
        }).start();
    }

    // Hands the shared copy to the app chosen in the share sheet: read only, and only files
    // of the one folder. Not exported; the share grants access to that file alone.
    public static final class ReplayProvider extends android.content.ContentProvider {
        static final String DIR = "share";

        private File file(Uri u) throws java.io.FileNotFoundException {
            String n = u.getLastPathSegment();
            Context c = getContext();
            if (c == null || n == null || !n.equals(safe(n))) throw new java.io.FileNotFoundException();
            File f = new File(new File(c.getCacheDir(), DIR), n);
            if (!f.isFile()) throw new java.io.FileNotFoundException();
            return f;
        }

        @Override public boolean onCreate() { return true; }
        @Override public String getType(Uri u) { return "application/octet-stream"; }

        @Override public android.os.ParcelFileDescriptor openFile(Uri u, String mode) throws java.io.FileNotFoundException {
            if (!"r".equals(mode)) throw new java.io.FileNotFoundException("read only");
            return android.os.ParcelFileDescriptor.open(file(u), android.os.ParcelFileDescriptor.MODE_READ_ONLY);
        }

        @Override public Cursor query(Uri u, String[] cols, String sel, String[] args, String order) {
            android.database.MatrixCursor c = new android.database.MatrixCursor(new String[] { OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE });
            try {
                File f = file(u);
                c.addRow(new Object[] { f.getName(), f.length() });
            } catch (java.io.FileNotFoundException e) {
                // no row
            }
            return c;
        }

        @Override public Uri insert(Uri u, android.content.ContentValues v) { return null; }
        @Override public int delete(Uri u, String s, String[] a) { return 0; }
        @Override public int update(Uri u, android.content.ContentValues v, String s, String[] a) { return 0; }
    }

    private static String displayName(ContentResolver cr, Uri u) {
        try (Cursor c = cr.query(u, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (Exception e) {
            // fall through
        }
        String s = u.getLastPathSegment();
        return s == null ? "rom" : s.substring(s.lastIndexOf('/') + 1);
    }

    private void copyTree(ContentResolver cr, Uri tree, String docId, File into, int depth) {
        if (depth > 8) return;
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
        String[] cols = { DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                          DocumentsContract.Document.COLUMN_MIME_TYPE };
        try (Cursor c = cr.query(children, cols, null, null, null)) {
            while (c != null && c.moveToNext()) {
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    copyTree(cr, tree, id, new File(into, safe(name)), depth + 1);
                } else {
                    into.mkdirs();
                    copyOne(cr, DocumentsContract.buildDocumentUriUsingTree(tree, id), into, name);
                }
            }
        } catch (Exception e) {
            mFailed++;
        }
    }

    private static String safe(String name) {
        String s = name == null ? "rom" : name.replace('/', '_').replace('\\', '_');
        return s.isEmpty() || s.equals(".") || s.equals("..") ? "rom" : s;
    }

    // never overwrites: the same name and size is taken as already there, another size gets " (2)"
    private void copyOne(ContentResolver cr, Uri u, File dir, String name) {
        name = safe(name);
        long size = -1;
        try (Cursor c = cr.query(u, new String[] { OpenableColumns.SIZE }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) size = c.getLong(0);
        } catch (Exception e) {
            // unknown size
        }
        File d = new File(dir, name);
        if (d.exists()) {
            if (size >= 0 && d.length() == size) return;
            int dot = name.lastIndexOf('.');
            String stem = dot > 0 ? name.substring(0, dot) : name, ext = dot > 0 ? name.substring(dot) : "";
            for (int k = 2; d.exists(); k++) d = new File(dir, stem + " (" + k + ")" + ext);
        }
        File tmp = new File(dir, d.getName() + ".part");
        try (InputStream in = cr.openInputStream(u); OutputStream out = new FileOutputStream(tmp)) {
            if (in == null) throw new java.io.IOException("no stream");
            byte[] buf = new byte[1 << 16];
            for (int n; (n = in.read(buf)) > 0;) out.write(buf, 0, n);
        } catch (Exception e) {
            tmp.delete();
            mFailed++;
            return;
        }
        if (tmp.renameTo(d)) mCopied++;
        else { tmp.delete(); mFailed++; }
    }

    // ------------------------------------------------------------------ D1: the second screen
    // Finds a second display with DisplayManager (never by model name), keeps a Presentation
    // on the screen the game is not on, and follows displays coming and going. On the AYN
    // Thor the top screen is the external (presentation) display, so the game is moved there
    // when the app starts; other devices report the bottom one, which then needs no move.
    // Phase D1 shows a test pattern that also draws every touch, to check touch routing.
    static final class DualScreen implements android.hardware.display.DisplayManager.DisplayListener {
        private final android.app.Activity mAct;
        private final android.hardware.display.DisplayManager mDm;
        private android.app.Presentation mPanel;
        private int mMode;
        private boolean mResumed;

        DualScreen(android.app.Activity a) {
            mAct = a;
            mDm = (android.hardware.display.DisplayManager) a.getSystemService(Context.DISPLAY_SERVICE);
            mMode = sDualMode >= 0 ? sDualMode : readMode(a);
            if (mDm != null) mDm.registerDisplayListener(this, new Handler(Looper.getMainLooper()));
        }

        // dual_screen= in nbajam_recomp.ini (the native side writes it); read here because the
        // move happens before native code runs
        static int readMode(Context c) {
            try {
                File f = new File(c.getExternalFilesDir(null), "nbajam_recomp.ini");
                try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(f))) {
                    for (String l; (l = r.readLine()) != null;) {
                        l = l.trim();
                        if (!l.startsWith("dual_screen")) continue;
                        String v = l.substring(l.indexOf('=') + 1).trim();
                        return v.equals("this") ? 1 : v.equals("other") ? 2 : v.equals("off") ? 3 : 0;
                    }
                }
            } catch (Exception e) {
                // no file yet: automatic
            }
            return 0;
        }

        static android.view.Display current(android.app.Activity a) {
            return Build.VERSION.SDK_INT >= 30 ? a.getDisplay() : a.getWindowManager().getDefaultDisplay();
        }

        static long area(android.view.Display d) {
            android.util.DisplayMetrics m = new android.util.DisplayMetrics();
            d.getRealMetrics(m);
            // physical size, so a small screen with many pixels is still the small one
            double w = m.widthPixels / Math.max(1.0, m.xdpi), h = m.heightPixels / Math.max(1.0, m.ydpi);
            return (long) (w * h * 1000);
        }

        // the presentation display that is not the one the activity is on, or null
        android.view.Display other() {
            if (mDm == null) return null;
            android.view.Display cur = current(mAct);
            for (android.view.Display d : mDm.getDisplays(android.hardware.display.DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
                if (cur == null || d.getDisplayId() != cur.getDisplayId()) return d;
            // a presentation display that the game is on: the panel goes on the built-in one
            if (cur != null && cur.getDisplayId() != android.view.Display.DEFAULT_DISPLAY) {
                android.view.Display d = mDm.getDisplay(android.view.Display.DEFAULT_DISPLAY);
                if (d != null) return d;
            }
            return null;
        }

        // Which display the game should open on, or -1 for wherever Android puts it. Read by
        // Launcher before the game's activity (and native code) exists.
        static int gameDisplay(android.app.Activity a) {
            if (Build.VERSION.SDK_INT < 26) return -1;
            int mode = readMode(a);
            if (mode == 1 || mode == 3) return -1;
            android.hardware.display.DisplayManager dm = (android.hardware.display.DisplayManager) a.getSystemService(Context.DISPLAY_SERVICE);
            android.view.Display cur = current(a);
            if (dm == null || cur == null) return -1;
            for (android.view.Display d : dm.getDisplays(android.hardware.display.DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
                if (d.getDisplayId() == cur.getDisplayId()) continue;
                if (mode == 0 && area(d) <= area(cur)) return -1;   // automatic: the larger screen
                return d.getDisplayId();
            }
            return -1;
        }

        void setMode(int mode) { mMode = mode; update(); }
        void resume() { mResumed = true; update(); }
        void pause() { mResumed = false; hide(); }

        String status() {
            android.view.Display d = other();
            if (d == null) return "One screen";
            android.util.DisplayMetrics m = new android.util.DisplayMetrics();
            d.getRealMetrics(m);
            return "Second screen: " + m.widthPixels + " x " + m.heightPixels + (mPanel != null ? ", in use" : mMode == 3 ? ", not used" : "");
        }

        private void hide() {
            if (mPanel != null) {
                try { mPanel.dismiss(); } catch (Exception e) { /* its display went away */ }
                mPanel = null;
            }
        }

        private void update() {
            android.view.Display d = mMode == 3 || !mResumed ? null : other();
            if (mPanel != null && (d == null || mPanel.getDisplay().getDisplayId() != d.getDisplayId())) hide();
            if (d == null || mPanel != null) return;
            try {
                mPanel = new android.app.Presentation(mAct, d);
                mPanel.setContentView(new PanelView(mPanel.getContext()));
                mPanel.setOnDismissListener(x -> { if (x == mPanel) mPanel = null; });
                mPanel.show();
            } catch (Exception e) {   // the display was removed meanwhile, or the system refused
                android.util.Log.w("NBAJam", "second screen: " + e);
                mPanel = null;
            }
        }

        @Override public void onDisplayAdded(int id) { update(); }
        @Override public void onDisplayRemoved(int id) { update(); }
        @Override public void onDisplayChanged(int id) { update(); }
    }

    // D2: the panel's surface. Native code draws into it (src/app/panel.cpp) and gets every
    // touch, as fractions of the panel, through a queue the main loop reads once a frame.
    static final class PanelView extends android.view.SurfaceView implements android.view.SurfaceHolder.Callback {
        PanelView(Context c) {
            super(c);
            getHolder().addCallback(this);
            setFocusable(true);
        }

        @Override public void surfaceCreated(android.view.SurfaceHolder h) { }
        @Override public void surfaceChanged(android.view.SurfaceHolder h, int format, int w, int ht) { nativePanelSurface(h.getSurface(), w, ht); }
        // returns only once native code has let go of the surface (it holds a lock while drawing)
        @Override public void surfaceDestroyed(android.view.SurfaceHolder h) { nativePanelSurface(null, 0, 0); }

        @Override
        public boolean onTouchEvent(android.view.MotionEvent e) {
            float w = Math.max(1, getWidth()), h = Math.max(1, getHeight());
            int a = e.getActionMasked();
            switch (a) {
                case android.view.MotionEvent.ACTION_DOWN:
                case android.view.MotionEvent.ACTION_POINTER_DOWN:
                case android.view.MotionEvent.ACTION_UP:
                case android.view.MotionEvent.ACTION_POINTER_UP: {
                    int k = e.getActionIndex();
                    boolean down = a == android.view.MotionEvent.ACTION_DOWN || a == android.view.MotionEvent.ACTION_POINTER_DOWN;
                    nativePanelTouch(down ? 0 : 2, e.getPointerId(k), e.getX(k) / w, e.getY(k) / h);
                    break;
                }
                case android.view.MotionEvent.ACTION_MOVE:
                    for (int k = 0; k < e.getPointerCount(); k++) nativePanelTouch(1, e.getPointerId(k), e.getX(k) / w, e.getY(k) / h);
                    break;
                case android.view.MotionEvent.ACTION_CANCEL:
                    // lifted outside the panel: never a choice
                    for (int k = 0; k < e.getPointerCount(); k++) nativePanelTouch(2, e.getPointerId(k), -1, -1);
                    break;
            }
            return true;
        }
    }

    // D1: the app's launcher entry. It shows nothing: it picks the screen for the game and opens
    // the game's activity there. Moving SDL's activity after it has started is not possible
    // (closing it shuts down the native side), so the choice is made before it exists.
    public static final class Launcher extends android.app.Activity {
        @Override
        protected void onCreate(Bundle state) {
            super.onCreate(state);
            Intent i = new Intent(this, NBAJamActivity.class);
            if (getIntent() != null && getIntent().getExtras() != null) i.putExtras(getIntent().getExtras());
            int id = DualScreen.gameDisplay(this);
            try {
                if (id >= 0) {
                    i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    android.app.ActivityOptions o = android.app.ActivityOptions.makeBasic();
                    o.setLaunchDisplayId(id);
                    startActivity(i, o.toBundle());
                } else {
                    startActivity(i);
                }
            } catch (Exception e) {
                // the system refused that display: open the game where Android puts it
                android.util.Log.w("NBAJam", "could not open the game on display " + id + ": " + e);
                startActivity(new Intent(this, NBAJamActivity.class));
            }
            finish();
        }
    }
}
