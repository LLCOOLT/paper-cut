package dev.ttyd.port;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ContentResolver;
import android.content.Context;
import android.os.Process;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;

/**
 * The move screen's ways to end, on a made-up Android (move_screen_test.py). Whatever happens to it, the lock is free
 * and the staging gone soon after, so Paper Cut starts and a move can begin again; and nothing but a finished move
 * changes a file. Each phone here has this app and an old one with other settings; process 1 is the game's, 2 the move's.
 */
public final class MoveScreenTest {
    static int checks, bad;
    static File phones;

    static void check(boolean ok, String what) {
        checks++;
        if (!ok) {
            bad++;
            System.out.println("FAIL " + what);
        }
    }

    interface Now { boolean yes(); }

    static boolean soon(Now n) throws Exception {
        for (int i = 0; i < 300 && !n.yes(); i++) {
            Thread.sleep(10);
        }
        return n.yes();
    }

    static void write(File f, String text) throws Exception {
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), text.getBytes(StandardCharsets.UTF_8));
    }

    static String read(File f) { return GameLibrary.readSmall(f); }

    // --- the screen, as a player sees it ---

    static Object part(MoveImportActivity a, String name) {
        try {
            Field f = MoveImportActivity.class.getDeclaredField(name);
            f.setAccessible(true);
            return f.get(a);
        } catch (Exception e) {
            throw new RuntimeException(e);
        }
    }

    static String title(MoveImportActivity a) { return ((TextView) part(a, "title")).text; }

    static Button button(MoveImportActivity a, String label) {
        for (View v : ((LinearLayout) part(a, "buttons")).views) {
            if (((Button) v).text.equals(label)) {
                return (Button) v;
            }
        }
        return null;
    }

    static boolean asks(MoveImportActivity a, String head, String answer) throws Exception {
        return soon(() -> title(a).equals(head) && button(a, answer) != null);
    }

    static void press(MoveImportActivity a, String label) {
        Button b = button(a, label);
        check(b != null, "no button " + label + " under " + title(a));
        if (b != null) {
            b.click.onClick(b);
        }
    }

    // --- a phone with both apps, the move's screen open on it ---

    static final Context context = new Context();
    static int phone;

    static MoveImportActivity opened() {
        MoveImportActivity a = new MoveImportActivity();
        a.intent.putExtra(MoveImportActivity.EXTRA_FROM, "jp");
        a.onCreate(null);
        return a;
    }

    static void phone(String what) throws Exception {
        System.out.println(what);
        Context.home = new File(phones, String.valueOf(++phone));
        ActivityManager.running.clear();
        Process.killed.clear();
        ContentResolver.opening = null;
        ContentResolver.old = new File(Context.home, "old_app");
        ContentResolver.manifest = new ArrayList<>();
        for (String[] f : new String[][] {{"settings.txt", "volume=1\n"}, {"notes.bin", "the old app's"}}) {
            File at = new File(ContentResolver.old, "files/" + f[0]);
            write(at, f[1]);
            ContentResolver.manifest.add(new String[] {"files", f[0], String.valueOf(at.length()), "1000", AppData.sha256(at)});
        }
        write(new File(context.getFilesDir(), "settings.txt"), "volume=9\n");
    }

    /** the game's process there, as Android lists it */
    static void gameProcess() {
        ActivityManager.RunningAppProcessInfo p = new ActivityManager.RunningAppProcessInfo();
        p.processName = context.getPackageName();
        p.pid = 1;
        ActivityManager.running.add(p);
    }

    static boolean lockFree() {
        AppData.Lock l = AppData.lock(context, false);
        if (l != null) {
            l.close();
        }
        return l != null;
    }

    static void nothingMoved(String when) throws Exception {
        check(soon(MoveScreenTest::lockFree), when + ": the lock is held on");
        check(!AppData.stagingFor(context, "files").exists(), when + ": the files are left staged");
        check(read(new File(context.getFilesDir(), "settings.txt")).equals("volume=9"), when + ": the settings changed");
        check(!new File(context.getFilesDir(), "notes.bin").exists(), when + ": a file came in");
        check(AppData.atStart(context), when + ": Paper Cut doesn't start");
        MoveImportActivity again = opened();
        press(again, "Start the move");
        check(asks(again, "Both apps have these files", "Cancel"), when + ": no other move begins: " + title(again));
        Activity.destroy(again);
        check(soon(MoveScreenTest::lockFree), when + ": the other move's lock is held on");
    }

    static final String BOTH = "Both apps have these files", OPEN = "Paper Cut is open";

    // --- its words ---

    /** what is put into a text: %1$s, %s... , each once, in order of their numbers */
    static String puts(String text) {
        java.util.TreeSet<String> out = new java.util.TreeSet<>();
        java.util.regex.Matcher m = java.util.regex.Pattern.compile("%(\\d\\$)?([a-zA-Z%])").matcher(text);
        while (m.find()) {
            out.add((m.group(1) == null ? "1$" : m.group(1)) + m.group(2));
        }
        return out.toString();
    }

    static void words() throws Exception {
        System.out.println("the move's words in every language");
        String[][] all = MoveWords.TEXT;
        check(all.length == PrepareActivity.CODES.length, all.length + " languages");
        for (int l = 0; l < all.length; l++) {
            String code = PrepareActivity.CODES[l];
            check(all[l].length == MoveWords.NEVER + 1, code + ": " + all[l].length + " texts");
            for (int i = 0; i < all[l].length && i < all[0].length; i++) {
                check(!all[l][i].isEmpty() && puts(all[l][i]).equals(puts(all[0][i])), code + ": " + all[l][i]);
                check(l == 0 || i == MoveWords.OK || !all[l][i].equals(all[0][i])
                        || code.equals("nl") && (i == MoveWords.GAME_OPEN || i == MoveWords.LATER), code + ": still English: " + all[l][i]);
                MoveWords.of(l, i, puts(all[0][i]).contains("1$d") ? (Object) 1L : "a", puts(all[0][i]).contains("2$d")
                        ? (Object) 2 : "b"); // (made, as the screen makes it)
            }
        }
        phone("a player whose Paper Cut is in German");
        write(new File(context.getFilesDir(), "settings.txt"), "volume=9\nmenu_language=2\n");
        MoveImportActivity a = opened();
        check(title(a).equals("Umzug aus Paper Cut (JP)"), "the first word: " + title(a));
        press(a, "Umzug starten");
        check(asks(a, "Beide Apps haben diese Dateien", "Abbrechen"), "asked which file: " + title(a));
        String body = ((TextView) part(a, "body")).text;
        check(body.contains("settings.txt (die ") && body.contains("Sicherungen von allem"), "the question: " + body);
        press(a, "Die dieser App behalten");
        check(soon(() -> title(a).equals("Umgezogen")), "its end: " + title(a));
        check(button(a, "Paper Cut öffnen") != null, "its last button");
    }

    static void run() throws Exception {
        phone("a move to its end, a start of Paper Cut waiting for it");
        MoveImportActivity a = opened();
        press(a, "Start the move");
        check(asks(a, BOTH, "Cancel"), "asked which file: " + title(a));
        check(!AppData.atStart(context), "a start in the middle of the move goes on");
        gameProcess(); // (that start's: PrepareActivity asks again until the move has ended)
        press(a, "Use Paper Cut (JP)'s");
        check(soon(() -> title(a).equals("Moved")), "a start that only waits is no open game to close: " + title(a));
        check(Process.killed.isEmpty(), "the waiting start was ended");
        check(a.result == MoveImportActivity.RESULT_OK, "the old app isn't told");
        check(read(new File(context.getFilesDir(), "settings.txt")).equals("volume=1"), "the moved settings aren't there");
        check(soon(MoveScreenTest::lockFree) && AppData.atStart(context), "Paper Cut doesn't start after the move");

        phone("a game that is open is asked for, and ended");
        gameProcess();
        MoveImportActivity b = opened();
        press(b, "Start the move");
        check(asks(b, OPEN, "Close it and go on"), "the open game isn't asked for: " + title(b));
        press(b, "Close it and go on");
        check(soon(() -> Process.killed.equals(Arrays.asList(1))), "the open game wasn't ended");
        ActivityManager.running.clear();
        check(asks(b, BOTH, "Cancel"), "asked which file: " + title(b));
        Activity.destroy(b);
        nothingMoved("swiped away after the game was closed");

        phone("swiped away, or made anew by Android, at a question");
        MoveImportActivity c = opened();
        press(c, "Start the move");
        check(asks(c, BOTH, "Cancel"), "asked which file: " + title(c));
        Activity.destroy(c);
        nothingMoved("swiped away at the files both apps have");
        phone("... at the open game's");
        gameProcess();
        MoveImportActivity d = opened();
        press(d, "Start the move");
        check(asks(d, OPEN, "Cancel"), "the open game isn't asked for: " + title(d));
        Activity.destroy(d);
        ActivityManager.running.clear();
        nothingMoved("swiped away at the open game");
        check(Process.killed.isEmpty(), "the open game was ended all the same");

        phone("swiped away in the middle of the copy, before any question");
        MoveImportActivity e = opened();
        ContentResolver.opening = () -> Activity.destroy(e);
        press(e, "Start the move");
        check(soon(() -> title(e).equals("Nothing was moved")), "the copy goes on with nobody there: " + title(e));
        ContentResolver.opening = null;
        nothingMoved("swiped away in the copy");

        phone("the lock, asked for again by the process that has it");
        AppData.Lock l = AppData.lock(context, false);
        check(l != null && AppData.lock(context, false) == null, "the lock was given twice");
        if (l != null) {
            l.close();
        }
        check(lockFree(), "the lock isn't given again");
    }

    public static void main(String[] args) throws Exception {
        phones = new File(args[0]);
        java.util.Locale.setDefault(java.util.Locale.US); // (the words asked for here)
        run();
        words();
        FirstScreenTest.run();
        System.out.println("move_screen_test: " + checks + " checks, " + bad + " failed");
        System.exit(bad != 0 ? 1 : 0); // (a move left waiting for its button has a thread still)
    }
}
