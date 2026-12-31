package dev.ttyd.port;

import android.app.Activity;
import android.content.res.AssetManager;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.File;
import java.lang.reflect.Field;
import java.util.concurrent.CountDownLatch;

/**
 * The app's first screen, on MoveScreenTest's made-up Android: the game's library is unpacked behind it, with the words
 * and the bar, and the game starts after that, once, whatever becomes of the screen meanwhile; a move is waited for.
 */
final class FirstScreenTest {
    private static final String LIBRARY = "Unpacking the game...", MOVE = "A move into Paper Cut isn't finished.";

    private static void check(boolean ok, String what) { MoveScreenTest.check(ok, what); }

    /** the first of a kind in the screen */
    private static <T> T find(View in, Class<T> kind) {
        if (kind.isInstance(in)) {
            return kind.cast(in);
        }
        if (in instanceof LinearLayout) {
            for (View v : ((LinearLayout) in).views) {
                T t = find(v, kind);
                if (t != null) {
                    return t;
                }
            }
        }
        return null;
    }

    private static String says(PrepareActivity a) {
        TextView t = a.content != null ? find(a.content, TextView.class) : null;
        return t != null ? t.text : "(an empty window)";
    }

    /** a start of the app: a new process (first), or one more screen in it */
    private static PrepareActivity start(boolean first) throws Exception {
        if (first) {
            for (String name : new String[] {"sDone", "sWorking", "sNextStart"}) {
                try {
                    Field f = PrepareActivity.class.getDeclaredField(name);
                    f.setAccessible(true);
                    f.setBoolean(null, false);
                } catch (NoSuchFieldException e) {
                    // (a checkout from before it)
                }
            }
            AppData.sStep = "";
            AppData.sProgress = 0;
        }
        PrepareActivity a = new PrepareActivity();
        a.onCreate(null);
        a.onStart();
        return a;
    }

    /** the game was started by it, this often */
    private static int games(PrepareActivity a) {
        int n = 0;
        for (android.content.Intent i : a.started) {
            n += i.to == GameActivity.class ? 1 : 0;
        }
        return n;
    }

    /** the library's reading stands at its half, until this is counted down */
    private static CountDownLatch held() {
        CountDownLatch on = new CountDownLatch(1);
        AssetManager.half = () -> {
            try {
                on.await();
            } catch (InterruptedException e) {
                // (goes on)
            }
        };
        return on;
    }

    private static File library() { return new File(MoveScreenTest.context.getNoBackupFilesDir(), "game/libmain_us.so"); }

    private static void phone(String what) throws Exception {
        MoveScreenTest.phone(what);
        java.util.Locale.setDefault(java.util.Locale.ENGLISH);
        check(AppData.atStart(MoveScreenTest.context), "the first start's backup"); // (made before: not what is looked at)
        AssetManager.library = new byte[200000];
        AssetManager.read = 0;
    }

    static void run() throws Exception {
        phone("the first start after an install or update: the library is unpacked behind the first screen");
        CountDownLatch on = held();
        File next = GameLibrary.nextStartFile(MoveScreenTest.context);
        MoveScreenTest.write(next, "Adisc.iso\n"); // (a disc chosen for this start, good for a minute)
        next.setLastModified(System.currentTimeMillis() - 50000);
        PrepareActivity a = start(true);
        check(MoveScreenTest.soon(() -> says(a).equals(LIBRARY)), "the first start says: " + says(a));
        check(MoveScreenTest.soon(() -> a.content != null && find(a.content, ProgressBar.class).progress == 50), "the bar stands still");
        check(games(a) == 0 && !library().isFile(), "the game starts before its library is there");
        // (the phone makes it anew, or the move's Open Paper Cut shows a second one: the work goes on, once)
        PrepareActivity b = start(false);
        Activity.destroy(a);
        check(MoveScreenTest.soon(() -> says(b).equals(LIBRARY)), "the screen made anew says: " + says(b));
        Thread.sleep(50);
        check(AssetManager.read == 1, "the library is unpacked by " + AssetManager.read + " at once");
        next.setLastModified(System.currentTimeMillis() - 50000);
        on.countDown();
        check(MoveScreenTest.soon(() -> games(b) == 1), "the game doesn't start after it");
        check(library().isFile() && library().length() == 200000, "the library isn't whole: " + library().length());
        check(b.finished && games(a) == 0, "the game was started twice");
        check(System.currentTimeMillis() - next.lastModified() < 30000, "the disc chosen for this start is too old by now");
        AssetManager.half = null;

        System.out.println("the next start: nothing to do, nothing shows");
        PrepareActivity c = start(true);
        check(games(c) == 1 && c.content == null && AssetManager.read == 1, "a plain start shows " + says(c));

        phone("... on a screen that is not in front when it is done");
        CountDownLatch there = held();
        PrepareActivity d = start(true);
        d.onStop();
        there.countDown();
        check(MoveScreenTest.soon(PrepareActivity::done), "the work doesn't end");
        Thread.sleep(50);
        check(games(d) == 0, "the game starts over another app");
        d.onStart();
        check(MoveScreenTest.soon(() -> games(d) == 1), "the game doesn't start once it is in front");

        phone("a start in the middle of a move: said, and the game starts after it");
        File staged = AppData.stagingFor(MoveScreenTest.context, "files");
        MoveScreenTest.write(new File(staged, "settings.txt"), "volume=1\n");
        AppData.Lock l = AppData.lock(MoveScreenTest.context, false);
        check(l != null, "no lock");
        PrepareActivity e = start(true);
        check(MoveScreenTest.soon(() -> says(e).equals(MOVE)), "a start in the middle of a move says: " + says(e));
        check(games(e) == 0 && find(e.content, android.widget.Button.class).visible == View.VISIBLE, "no way to the move's screen");
        l.close();
        check(MoveScreenTest.soon(() -> games(e) == 1), "the game doesn't start after the move");
        check(library().isFile(), "its library isn't unpacked");
        AssetManager.library = null;
    }
}
