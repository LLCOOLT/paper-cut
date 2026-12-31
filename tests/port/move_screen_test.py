"""Compiles and runs tests/port/MoveScreenTest.java: the Android move screen itself (MoveImportActivity.java with AppData.java
and GameLibrary.java) on a made-up Android, the FAKES below, for the ways it can end: answered, swiped away at a
question or in the middle of the copy, with a start of Paper Cut waiting for it; and tests/port/FirstScreenTest.java, the
app's first screen (PrepareActivity.java): the game's library unpacked behind it, a move waited for; and the move's words
(MoveWords.java) in every language of the menus. Needs a JDK only:
$JAVA_HOME's, or the PATH's. Also looks at the manifest: neither screen is made anew by a change the game's stays for.

  python tests/port/move_screen_test.py [the app's src/main folder of another checkout]     (exit 1 on a failed check; 77 without a JDK)
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MAIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "../../port/android/app/src/main")

# what the four files use of Android: "package.Class": its text (one that isn't said public is made so)
FAKES = {
    "android.R": "public class R { public static class attr { public static int progressBarStyleHorizontal; } }",
    "android.app.Activity": """public class Activity extends android.content.Context {
        public static final int RESULT_OK = -1;
        public android.content.Intent intent = new android.content.Intent();
        public volatile boolean finished; public volatile int result;
        protected void onCreate(android.os.Bundle b) {}
        protected void onStart() {}
        protected void onStop() {}
        protected void onDestroy() {}
        public static void destroy(Activity a) { a.destroyed = true; a.onDestroy(); }
        public volatile boolean destroyed; public volatile android.view.View content;
        public final java.util.List<android.content.Intent> started = new java.util.concurrent.CopyOnWriteArrayList<>();
        public boolean isFinishing() { return finished; }
        public boolean isDestroyed() { return destroyed; }
        public boolean moveTaskToBack(boolean root) { return true; }
        public void overridePendingTransition(int in, int out) {}
        public void onBackPressed() {}
        public void finish() { finished = true; }
        public android.content.Intent getIntent() { return intent; }
        public String getCallingPackage() { return null; }
        public void setContentView(android.view.View v) { content = v; }
        public void setResult(int r, android.content.Intent i) { result = r; }
        public void startActivity(android.content.Intent i) { started.add(i); } }""",
    "android.app.ActivityManager": """public class ActivityManager {
        public static final java.util.List<RunningAppProcessInfo> running = new java.util.concurrent.CopyOnWriteArrayList<>();
        public java.util.List<RunningAppProcessInfo> getRunningAppProcesses() { return running; }
        public java.util.List<AppTask> getAppTasks() { return java.util.List.of(); }
        public static class AppTask { public TaskInfo getTaskInfo() { return null; } public void moveToFront() {} }
        public static class TaskInfo { public android.content.ComponentName topActivity; }
        public static class RunningAppProcessInfo { public String processName; public int pid; } }""",
    "android.content.ClipData": """public class ClipData {
        public int getItemCount() { return 0; }
        public Item getItemAt(int i) { return null; }
        public static class Item { public android.net.Uri getUri() { return null; } } }""",
    "android.content.ContentResolver": """public class ContentResolver {
        public static java.io.File old; public static java.util.List<String[]> manifest; public static Runnable opening;
        public void takePersistableUriPermission(android.net.Uri u, int mode) {}
        public android.database.Cursor query(android.net.Uri u, String[] p, String s, String[] a, String o) {
            return new android.database.Cursor(manifest); }
        public android.os.ParcelFileDescriptor openFileDescriptor(android.net.Uri u, String mode) throws java.io.IOException {
            if (opening != null) { opening.run(); }
            return new android.os.ParcelFileDescriptor(new java.io.File(old, u.toString().split("/file/")[1])); } }""",
    "android.content.ComponentName": "public class ComponentName { public String getClassName() { return \"\"; } }",
    "android.content.Context": """public class Context {
        public Context getApplicationContext() { return this; }
        public static final String ACTIVITY_SERVICE = "activity";
        public static java.io.File home;
        private java.io.File dir(String n) { java.io.File d = new java.io.File(home, n); d.mkdirs(); return d; }
        public java.io.File getFilesDir() { return dir("files"); }
        public java.io.File getExternalFilesDir(String t) { return dir("external"); }
        public java.io.File getNoBackupFilesDir() { return dir("no_backup"); }
        public String getPackageName() { return "dev.ttyd.port.us"; }
        public android.content.pm.PackageManager getPackageManager() { return new android.content.pm.PackageManager(); }
        public ContentResolver getContentResolver() { return new ContentResolver(); }
        public android.content.res.Resources getResources() { return new android.content.res.Resources(); }
        public android.content.res.AssetManager getAssets() { return new android.content.res.AssetManager(); }
        public Object getSystemService(String n) { return new android.app.ActivityManager(); }
        public int checkUriPermission(android.net.Uri u, int pid, int uid, int mode) { return 0; } }""",
    "android.content.Intent": """public class Intent {
        public static final int FLAG_GRANT_READ_URI_PERMISSION = 1, FLAG_GRANT_WRITE_URI_PERMISSION = 2,
            FLAG_ACTIVITY_NEW_TASK = 4, FLAG_ACTIVITY_CLEAR_TASK = 8, FLAG_ACTIVITY_EXCLUDE_FROM_RECENTS = 16,
            FLAG_ACTIVITY_NO_HISTORY = 32;
        public Class<?> to; private int flags;
        private final java.util.Map<String, Object> extras = new java.util.HashMap<>();
        public Intent() {}
        public Intent(Intent like) { extras.putAll(like.extras); flags = like.flags; }
        public Intent(Context c, Class<?> to) {}
        public Intent setClass(Context c, Class<?> t) { to = t; return this; }
        public Intent setFlags(int f) { flags = f; return this; }
        public int getFlags() { return flags; }
        public Intent putExtra(String k, Object v) { extras.put(k, v); return this; }
        public String getStringExtra(String k) { return (String) extras.get(k); }
        public ClipData getClipData() { return null; }
        public Intent addFlags(int f) { return this; } }""",
    "android.content.pm.PackageInfo": "public class PackageInfo { public long lastUpdateTime; public long getLongVersionCode() { return 1; } }",
    "android.content.pm.PackageManager": """public class PackageManager {
        public static final int PERMISSION_GRANTED = 0, SIGNATURE_MATCH = 0;
        public android.content.Intent getLaunchIntentForPackage(String p) { return null; }
        public int checkSignatures(String a, String b) { return 0; }
        public PackageInfo getPackageInfo(String p, int f) { return new PackageInfo(); } }""",
    "android.content.res.AssetManager": """public class AssetManager {
        // (the universal app's library, none by default; the first half of it read, then `half` is asked)
        public static volatile byte[] library; public static volatile Runnable half; public static volatile int read;
        public String[] list(String p) { return library != null ? new String[] {"libmain_us.lib"} : null; }
        public java.io.InputStream open(String p) throws java.io.IOException {
            if (library == null || !p.endsWith("/libmain_us.lib")) { throw new java.io.IOException(p); }
            return new java.io.ByteArrayInputStream(library) {
                public int read(byte[] b, int at, int n) {
                    if (pos == 0) { read++; } else if (half != null) { half.run(); }
                    return super.read(b, at, Math.min(n, library.length / 2)); } }; } }""",
    "android.content.res.ColorStateList": "public class ColorStateList { public static ColorStateList valueOf(int c) { return null; } }",
    "android.content.res.Resources": """public class Resources {
        public android.util.DisplayMetrics getDisplayMetrics() { return new android.util.DisplayMetrics(); } }""",
    "android.database.Cursor": """public class Cursor implements java.io.Closeable {
        private static final java.util.List<String> NAMES = java.util.List.of("root", "path", "size", "mtime", "sha256");
        private final java.util.List<String[]> rows; private int at = -1;
        public Cursor(java.util.List<String[]> r) { rows = r; }
        public boolean moveToNext() { return ++at < rows.size(); }
        public int getColumnIndexOrThrow(String n) { return NAMES.indexOf(n); }
        public String getString(int c) { return rows.get(at)[c]; }
        public long getLong(int c) { return Long.parseLong(rows.get(at)[c]); }
        public void close() {} }""",
    "android.graphics.Bitmap": "public class Bitmap {}",
    "android.graphics.BitmapFactory": "public class BitmapFactory { public static Bitmap decodeStream(java.io.InputStream i) { return null; } }",
    "android.graphics.Color": "public class Color { public static int rgb(int r, int g, int b) { return 0; } }",
    "android.graphics.Typeface": """public class Typeface {
        public static final Typeface DEFAULT_BOLD = null;
        public static Typeface createFromAsset(android.content.res.AssetManager a, String n) { return null; } }""",
    "android.graphics.drawable.GradientDrawable": """public class GradientDrawable {
        public void setColor(int c) {}
        public void setCornerRadius(float r) {}
        public void setStroke(int w, int c) {} }""",
    "android.net.Uri": """public class Uri {
        private final String text;
        private Uri(String t) { text = t; }
        public static Uri parse(String t) { return new Uri(t); }
        public static String encode(String t, String allow) { return t; }
        public String toString() { return text; } }""",
    "android.os.Build": "public class Build { public static final String[] SUPPORTED_ABIS = {\"arm64-v8a\"}; }",
    "android.os.Bundle": "public class Bundle {}",
    "android.os.Handler": """public class Handler {
        private static final java.util.concurrent.ScheduledExecutorService MAIN =
            java.util.concurrent.Executors.newSingleThreadScheduledExecutor(r -> { Thread t = new Thread(r); t.setDaemon(true); return t; });
        public Handler(Looper l) {}
        public boolean post(Runnable r) { r.run(); return true; }
        public boolean postDelayed(Runnable r, long ms) {
            MAIN.schedule(r, Math.max(1, ms / 100), java.util.concurrent.TimeUnit.MILLISECONDS); return true; } }""",
    "android.os.Looper": "public class Looper { public static Looper getMainLooper() { return null; } }",
    "android.os.ParcelFileDescriptor": """public class ParcelFileDescriptor implements java.io.Closeable {
        private final java.io.FileInputStream in;
        public ParcelFileDescriptor(java.io.File f) throws java.io.IOException { in = new java.io.FileInputStream(f); }
        public java.io.FileDescriptor getFileDescriptor() { try { return in.getFD(); } catch (java.io.IOException e) { return null; } }
        public void close() throws java.io.IOException { in.close(); } }""",
    # (the move's thread is the ":move" process here, every other one the game's)
    "android.os.Process": """public class Process {
        public static final java.util.List<Integer> killed = new java.util.concurrent.CopyOnWriteArrayList<>();
        public static int myPid() { return Thread.currentThread().getName().equals("papercut-move") ? 2 : 1; }
        public static int myUid() { return 0; }
        public static void killProcess(int pid) { killed.add(pid); } }""",
    # (a hundred times as fast)
    "android.os.SystemClock": """public class SystemClock {
        public static long uptimeMillis() { return System.nanoTime() / 10000; }
        public static void sleep(long ms) { try { Thread.sleep(Math.max(1, ms / 100)); } catch (InterruptedException e) { } } }""",
    "android.provider.DocumentsContract": """public class DocumentsContract {
        public static boolean isTreeUri(android.net.Uri u) { return false; }
        public static String getTreeDocumentId(android.net.Uri u) { return ""; }
        public static android.net.Uri buildChildDocumentsUriUsingTree(android.net.Uri u, String id) { return u; } }""",
    "android.system.Os": """public class Os {
        public static void rename(String a, String b) throws java.io.IOException {
            java.nio.file.Files.move(java.nio.file.Path.of(a), java.nio.file.Path.of(b), java.nio.file.StandardCopyOption.REPLACE_EXISTING); } }""",
    "android.util.DisplayMetrics": "public class DisplayMetrics { public float density = 1; public int widthPixels = 800, heightPixels = 400; }",
    "android.util.Log": """public class Log {
        private static int say(String m) { System.out.println("  " + m); return 0; }
        public static int i(String t, String m) { return say(m); }
        public static int w(String t, String m) { return say(m); }
        public static int e(String t, String m) { return say(m); }
        public static int e(String t, String m, Throwable x) { return say(m + ": " + x); } }""",
    "android.util.TypedValue": "public class TypedValue { public static final int COMPLEX_UNIT_SP = 2; }",
    "android.view.Gravity": "public class Gravity { public static final int START = 1, END = 2, CENTER = 3, CENTER_HORIZONTAL = 4; }",
    "android.view.Window": "public class Window {}",
    "android.view.WindowManager": "public class WindowManager {}",
    "android.view.View": """public class View {
        public static final int GONE = 8, VISIBLE = 0;
        public interface OnClickListener { void onClick(View v); }
        public OnClickListener click; public volatile int visible = VISIBLE;
        public View() {}
        public View(android.content.Context c) {}
        public void setBackground(android.graphics.drawable.GradientDrawable d) {}
        public void setBackgroundColor(int c) {}
        public void setElevation(float e) {}
        public void setClipToOutline(boolean b) {}
        public void setScaleY(float s) {}
        public void setOnClickListener(OnClickListener c) { click = c; }
        public void setVisibility(int v) { visible = v; }
        public void setPadding(int a, int b, int c, int d) {} }""",
    "android.widget.Button": "public class Button extends TextView { public Button(android.content.Context c) { super(c); } public void setAllCaps(boolean b) {} }",
    "android.widget.FrameLayout": """public class FrameLayout extends LinearLayout {
        public FrameLayout(android.content.Context c) { super(c); }
        public static class LayoutParams extends LinearLayout.LayoutParams {
            public LayoutParams(int w, int h, int g) { super(w, h); } } }""",
    "android.widget.ImageView": """public class ImageView extends android.view.View {
        public ImageView(android.content.Context c) {}
        public void setImageBitmap(android.graphics.Bitmap b) {} }""",
    "android.widget.LinearLayout": """public class LinearLayout extends android.view.View {
        public static class LayoutParams {
            public static final int MATCH_PARENT = -1, WRAP_CONTENT = -2;
            public int topMargin;
            public LayoutParams(int w, int h) {} }
        public void addView(android.view.View v, LayoutParams p) { views.add(v); }
        public static final int VERTICAL = 1;
        public final java.util.List<android.view.View> views = new java.util.concurrent.CopyOnWriteArrayList<>();
        public LinearLayout(android.content.Context c) {}
        public void setOrientation(int o) {}
        public void setGravity(int g) {}
        public void addView(android.view.View v) { views.add(v); }
        public void removeAllViews() { views.clear(); } }""",
    "android.widget.ProgressBar": """public class ProgressBar extends android.view.View {
        public ProgressBar(android.content.Context c, Object a, int style) {}
        public volatile int progress;
        public void setMax(int m) {}
        public void setProgressTintList(android.content.res.ColorStateList c) {}
        public void setProgressBackgroundTintList(android.content.res.ColorStateList c) {}
        public void setProgress(int p) { progress = p; } }""",
    "android.widget.ScrollView": "public class ScrollView extends LinearLayout { public ScrollView(android.content.Context c) { super(c); } }",
    "android.widget.TextView": """public class TextView extends android.view.View {
        public volatile String text = "";
        public TextView(android.content.Context c) {}
        public void setText(CharSequence t) { text = t.toString(); }
        public CharSequence getText() { return text; }
        public void setTextColor(int c) {}
        public void setTextSize(float s) {}
        public void setGravity(int g) {}
        public void setTypeface(android.graphics.Typeface t) {}
        public void setTextSize(int unit, float s) {} }""",
    "android.widget.Toast": """public class Toast {
        public static final int LENGTH_LONG = 1;
        public static Toast makeText(android.content.Context c, CharSequence t, int l) { return new Toast(); }
        public void show() {} }""",
    # (the game: only named, and asked whether an old app is there)
    "dev.ttyd.port.GameActivity": "class GameActivity extends android.app.Activity {}",
    "dev.ttyd.port.TtydActivity": "class TtydActivity { static int oldAppState(android.content.Context c, String from) { return 0; } }",
}


def tool(name):
    home = os.environ.get("JAVA_HOME")
    found = shutil.which(name, path=os.path.join(home, "bin")) if home else None
    return found or shutil.which(name)


def kept_through(manifest, activity):
    """the changes an activity stays for (android:configChanges)"""
    block = re.search(r"<activity\s[^>]*android:name=\"\.%s\"[^>]*>" % activity, manifest)
    return set(re.search(r"android:configChanges=\"([^\"]*)\"", block[0])[1].split("|"))


def main():
    with open(os.path.join(MAIN, "AndroidManifest.xml"), encoding="utf-8") as f:
        manifest = f.read()
    bad = 0
    for screen in ("MoveImportActivity", "PrepareActivity"):
        less = kept_through(manifest, "GameActivity") - kept_through(manifest, screen)
        if less:
            print("FAIL %s is made anew, its work under way, by a change of: %s" % (screen, ", ".join(sorted(less))))
            bad = 1
    javac, java = tool("javac"), tool("java")
    if not javac or not java:
        print("move_screen_test: no JDK found, not run")
        return bad or 77
    with tempfile.TemporaryDirectory() as out:
        sources = [os.path.join(MAIN, "java/dev/ttyd/port", n + ".java") for n in ("MoveImportActivity", "MoveWords", "AppData",
                                                                                         "GameLibrary", "PrepareActivity")]
        sources += [os.path.join(HERE, "MoveScreenTest.java"), os.path.join(HERE, "FirstScreenTest.java")]
        for name, text in FAKES.items():
            package, cls = name.rsplit(".", 1)
            path = os.path.join(out, "fakes", *package.split("."), cls + ".java")
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8") as f:
                f.write("package %s;\n%s\n" % (package, text))
            sources.append(path)
        if subprocess.call([javac, "-nowarn", "-encoding", "UTF-8", "-d", os.path.join(out, "classes")] + sources) != 0:
            return 1
        return subprocess.call([java, "-cp", os.path.join(out, "classes"), "dev.ttyd.port.MoveScreenTest",
                                os.path.join(out, "phone")]) or bad


sys.exit(main())
