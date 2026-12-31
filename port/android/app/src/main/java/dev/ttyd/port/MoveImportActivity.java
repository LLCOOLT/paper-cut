package dev.ttyd.port;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.Process;
import android.provider.DocumentsContract;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.CountDownLatch;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * The move into the universal app from an old one-version app (Paper Cut (JP) or (EU), updated to its small
 * bridge, port/android/bridge): the bridge's files (its user folder and external files folder: saves, settings,
 * the library, a disc image kept there) are read through its provider, which only an app signed with the same key
 * may read, each against the SHA-256 list the bridge makes of its own files. Nothing in the old app is changed.
 *
 * Steps, each safe to end at any point (AppData): everything is copied into staging and checked first (sizes,
 * SHA-256, memory card files whole and Paper Mario's, settings readable); the game is closed (its files must not
 * change under the move); files both apps have and that differ are the player's choice (never replaced without
 * asking; the side not used is kept in a backup either way); a whole-folder backup of this app is made and read
 * back; then the journal and the renames. The bridge gets the result (RESULT_OK with "verified") only after that.
 *
 * Started by the bridge (startActivityForResult, extra "from": "jp" or "eu"), or from this app's own launcher
 * (TtydActivity.moveStart). Runs in its own process (":move"), so the game's can be ended.
 */
public class MoveImportActivity extends Activity {
    static final String TAG = "ttyd";
    static final String EXTRA_FROM = "from";
    static final String EXTRA_VERIFIED = "verified";
    static final String EXTRA_FILES = "files";

    private final Handler ui = new Handler(Looper.getMainLooper());
    private TextView title, body;
    private ProgressBar progress;
    private LinearLayout buttons;
    private String from, fromPackage, fromName;
    private int lang; // (the player's language as this screen opened: the move brings other settings)

    private String w(int which, Object... with) { return MoveWords.of(lang, which, with); }

    static String nameOf(String from) { return "Paper Cut (" + from.toUpperCase(Locale.ROOT) + ")"; }

    static String packageOf(Context c, String from) {
        String own = c.getPackageName(); // dev.ttyd.port.us
        return own.substring(0, own.lastIndexOf('.')) + "." + from;
    }

    /** The marker a finished move leaves ("time files"), read by the launcher's notice and the bridge. */
    static File marker(Context c, String from) { return new File(AppData.moveDir(c), "imported-" + from + ".txt"); }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        from = getIntent().getStringExtra(EXTRA_FROM);
        if (!"jp".equals(from) && !"eu".equals(from)) {
            finish();
            return;
        }
        fromPackage = packageOf(this, from);
        fromName = nameOf(from);
        lang = PrepareActivity.language(this);
        build();
        // (another app may start this: only the bridge, signed with this app's key, or this app goes on)
        String caller = getCallingPackage();
        if (caller != null && !caller.equals(getPackageName())
                && getPackageManager().checkSignatures(caller, getPackageName()) != PackageManager.SIGNATURE_MATCH) {
            say(w(MoveWords.NOT_ALLOWED), w(MoveWords.OWN_APPS), null);
            return;
        }
        keepDiscAccess(getIntent());
        say(w(MoveWords.FROM_HEAD, fromName), w(MoveWords.FROM, fromName), null);
        addButton(w(MoveWords.START), v -> start());
        addButton(w(MoveWords.CANCEL), v -> finish());
    }

    // --- the screen ---

    private void build() {
        int pad = dp(20);
        ScrollView scroll = new ScrollView(this);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(pad, pad, pad, pad);
        title = new TextView(this);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
        body = new TextView(this);
        body.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        body.setPadding(0, dp(12), 0, dp(12));
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setVisibility(View.GONE);
        buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.VERTICAL);
        buttons.setGravity(Gravity.START);
        col.addView(title);
        col.addView(body);
        col.addView(progress);
        col.addView(buttons);
        scroll.addView(col);
        setContentView(scroll);
    }

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    private void say(String head, String text, Integer percent) {
        ui.post(() -> {
            if (head != null) {
                title.setText(head);
            }
            body.setText(text);
            progress.setVisibility(percent == null ? View.GONE : View.VISIBLE);
            if (percent != null) {
                progress.setProgress(percent);
            }
            buttons.removeAllViews();
        });
    }

    private void addButton(String label, View.OnClickListener click) {
        ui.post(() -> {
            Button b = new Button(this);
            b.setText(label);
            b.setAllCaps(false);
            b.setOnClickListener(click);
            buttons.addView(b);
        });
    }

    private volatile CountDownLatch asked; // the question that stands
    private volatile boolean gone;         // this screen is: nobody sees or answers anything here any more

    /** The player's answer to a question on the move's thread: the index of the button pressed; -1 when the screen has
     * gone, which every caller takes for Cancel. */
    private int ask(String head, String text, String... choices) {
        final int[] answer = {-1};
        final CountDownLatch done = new CountDownLatch(1);
        asked = done;
        if (gone) { // (looked at after the line above, as onDestroy goes the other way round: one of them sees the other)
            return -1;
        }
        say(head, text, null);
        for (int i = 0; i < choices.length; i++) {
            final int k = i;
            addButton(choices[i], v -> {
                answer[0] = k;
                done.countDown();
            });
        }
        try {
            done.await();
        } catch (InterruptedException e) {
            return -1;
        }
        return answer[0];
    }

    /** Swiped away in the recent apps, or made anew by Android: the move ends as with Cancel, nothing changed. Its thread
     * went on waiting for a button of a screen that was gone, with the lock held and the files staged, so no start of
     * Paper Cut got past "A move isn't finished" and no other move began, until this process ended. */
    @Override
    protected void onDestroy() {
        super.onDestroy();
        gone = true;
        CountDownLatch question = asked;
        if (question != null) {
            question.countDown();
        }
    }

    @Override
    public void onBackPressed() {
        // (not while files are being put in place: the journal makes that safe, but the player waits for the end)
        if (!busy) {
            super.onBackPressed();
        }
    }

    private volatile boolean busy;

    // --- the links: the bridge passes its own lasting access to the disc images and folders it had picked ---

    private final List<String> refused = new ArrayList<>(); // folders whose files can't be read with what came over

    private void keepDiscAccess(Intent intent) {
        ClipData clip = intent.getClipData();
        if (clip == null) {
            return;
        }
        for (int i = 0; i < clip.getItemCount(); i++) {
            Uri uri = clip.getItemAt(i).getUri();
            if (uri == null) {
                continue;
            }
            final int read = Intent.FLAG_GRANT_READ_URI_PERMISSION, write = Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
            if (!take(uri, read | write)) { // (the saves' sync folder is written too; the rest came to be read)
                take(uri, read);
            }
            if (!DocumentsContract.isTreeUri(uri)) {
                continue;
            }
            // (the move app of 0.7.0 gives a folder's address without what is in it: said at the end)
            Uri inside = DocumentsContract.buildChildDocumentsUriUsingTree(uri, DocumentsContract.getTreeDocumentId(uri));
            if (checkUriPermission(inside, Process.myPid(), Process.myUid(), read) != PackageManager.PERMISSION_GRANTED) {
                String id = DocumentsContract.getTreeDocumentId(uri);
                refused.add(id.substring(Math.max(id.lastIndexOf('/'), id.lastIndexOf(':')) + 1));
                Log.w(TAG, "move: the files in " + uri + " can't be read: to be picked again");
            }
        }
    }

    private boolean take(Uri uri, int mode) {
        try {
            getContentResolver().takePersistableUriPermission(uri, mode);
            Log.i(TAG, "move: lasting access to " + uri
                    + ((mode & Intent.FLAG_GRANT_WRITE_URI_PERMISSION) != 0 ? " (to write too)" : ""));
            return true;
        } catch (SecurityException e) {
            if ((mode & Intent.FLAG_GRANT_WRITE_URI_PERMISSION) == 0) {
                Log.w(TAG, "move: no lasting access to " + uri + ": " + e);
            }
            return false;
        }
    }

    // --- the move ---

    static final class Entry {
        String root, path, sha256;
        long size, mtime;
        boolean disc;
    }

    private void start() {
        busy = true;
        new Thread(this::run, "papercut-move").start();
    }

    private void run() {
        try (AppData.Lock lock = AppData.lock(this, false)) {
            if (lock == null) {
                fail(w(MoveWords.RUNNING));
                return;
            }
            AppData.rollForward(this);
            moveLocked();
        } catch (Throwable t) {
            Log.e(TAG, "move: failed", t);
            AppData.deleteTree(AppData.stagingFor(this, "files"));
            AppData.deleteTree(AppData.stagingFor(this, "external"));
            fail(w(MoveWords.WRONG, t.getMessage()));
        } finally {
            busy = false;
        }
    }

    private void fail(String why) {
        say(w(MoveWords.NOTHING), why + "\n\n" + w(MoveWords.UNCHANGED, fromName), null);
        addButton(w(MoveWords.CLOSE), v -> finish());
    }

    private Uri providerUri(String path) { return Uri.parse("content://" + fromPackage + ".move/" + path); }

    private final List<String> left = new ArrayList<>(); // files not brought in, for their names (AppData.canPut)

    private List<Entry> readManifest() {
        List<Entry> out = new ArrayList<>();
        left.clear();
        try (Cursor c = getContentResolver().query(providerUri("manifest"), null, null, null, null)) {
            if (c == null) {
                return null;
            }
            while (c.moveToNext()) {
                Entry e = new Entry();
                e.root = c.getString(c.getColumnIndexOrThrow("root"));
                e.path = c.getString(c.getColumnIndexOrThrow("path"));
                e.size = c.getLong(c.getColumnIndexOrThrow("size"));
                e.mtime = c.getLong(c.getColumnIndexOrThrow("mtime"));
                e.sha256 = c.getString(c.getColumnIndexOrThrow("sha256"));
                e.disc = AppData.isDiscImage(e.path);
                if (!(e.root.equals("files") || e.root.equals("external"))) {
                    return null;
                }
                if (!AppData.canPut(e.path)) {
                    left.add(e.path); // (one odd file never keeps the saves from moving)
                    continue;
                }
                if (AppData.notMoved(e.path)) {
                    continue; // (the GPU's caches, run records: this app has its own)
                }
                out.add(e);
            }
        } catch (Exception e) {
            Log.w(TAG, "move: the manifest couldn't be read: " + e);
            return null;
        }
        return out;
    }

    private void moveLocked() throws Exception {
        say(w(MoveWords.READING, fromName), w(MoveWords.LISTING), 0);
        List<Entry> entries = readManifest();
        if (entries == null) {
            fail(w(MoveWords.UNREAD, fromName, "move-from-" + from));
            return;
        }
        if (entries.isEmpty()) {
            fail(w(MoveWords.NONE, fromName));
            return;
        }
        // room: each data folder's staging beside it (a disc image is the big one; it can stay behind)
        long needFiles = 0, needExt = 0, discBytes = 0;
        for (Entry e : entries) {
            if (e.disc) {
                discBytes += e.size;
            }
            if (e.root.equals("external")) {
                needExt += e.size;
            } else {
                needFiles += e.size;
            }
        }
        long margin = 64L << 20;
        boolean sameFs = AppData.externalDir(this) == null; // (no external folder: everything to the internal one)
        long freeFiles = AppData.usable(AppData.userDir(this));
        long freeExt = AppData.usable(AppData.externalDir(this));
        // (the backup made below needs about the non-disc size again)
        long backupNeed = needFiles + needExt - discBytes;
        boolean fits = freeFiles >= needFiles + backupNeed + margin && (sameFs || freeExt >= needExt + margin);
        boolean skipDiscs = false;
        if (!fits) {
            long withoutDisc = needFiles + needExt - discBytes;
            boolean fitsWithout = discBytes > 0 && freeFiles >= withoutDisc + backupNeed + margin;
            if (!fitsWithout) {
                fail(w(MoveWords.FULL, (needFiles + needExt + backupNeed + margin) >> 20));
                return;
            }
            int a = ask(w(MoveWords.DISC_HEAD), w(MoveWords.DISC, discBytes >> 20), w(MoveWords.NO_DISC),
                    w(MoveWords.CANCEL));
            if (a != 0) {
                fail(w(MoveWords.CANCELLED));
                return;
            }
            skipDiscs = true;
        }
        // copy into staging, each checked against the bridge's checksum
        List<String[]> staged = new ArrayList<>(); // staged path, final path, rel ("root/path")
        renamed.clear();
        long total = 0, done = 0;
        for (Entry e : entries) {
            if (!(skipDiscs && e.disc)) {
                total += e.size;
            }
        }
        for (Entry e : entries) {
            if (skipDiscs && e.disc) {
                continue;
            }
            File stage = AppData.stagingFor(this, e.root), base = AppData.rootDir(this, e.root);
            if (stage == null || base == null) {
                fail(w(MoveWords.NO_FOLDER));
                return;
            }
            // a disc image where this app already has one by that name (both apps' disc.iso): it arrives beside it
            // under a name of its own, so neither disc is replaced (library.txt and the rest follow: rewritePaths)
            String dest = e.path;
            File there = new File(base, dest);
            if (e.disc && there.exists()) {
                if (there.length() == e.size && AppData.sha256(there).equals(e.sha256)) {
                    continue; // (the same disc already here)
                }
                int dot = e.path.lastIndexOf('.');
                boolean have = false;
                for (int n = 1; there.exists() && !have; n++) {
                    dest = e.path.substring(0, dot) + "-" + from + (n > 1 ? "-" + n : "") + e.path.substring(dot);
                    there = new File(base, dest);
                    // (a move again: the disc an earlier move brought is here under its own name already; copied
                    // again, each move added another whole disc image beside it)
                    have = there.exists() && there.length() == e.size && AppData.sha256(there).equals(e.sha256);
                }
                renamed.add(new String[] {e.path, dest});
                if (have) {
                    continue; // (library.txt and the rest still follow to that name: rewritePaths)
                }
            }
            File out = new File(stage, dest);
            out.getParentFile().mkdirs();
            String got;
            try (ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(
                         providerUri("file/" + e.root + "/" + Uri.encode(e.path, "/")), "r");
                 InputStream in = new FileInputStream(pfd.getFileDescriptor()) {
                     @Override
                     public int read(byte[] b) throws IOException {
                         if (gone) { // (Android may stop a process with no screen half way, for as long as it likes)
                             throw new IOException("the move's screen was closed");
                         }
                         return super.read(b);
                     }
                 };
                 FileOutputStream os = new FileOutputStream(out)) {
                got = AppData.sha256(in, os);
                os.getFD().sync();
            } catch (Exception ex) {
                cleanStaging();
                fail(w(MoveWords.COPY_FAILED, e.path, ex.getMessage()));
                return;
            }
            if (out.length() != e.size || !got.equals(e.sha256)) {
                cleanStaging();
                fail(w(MoveWords.NOT_WHOLE, e.path));
                return;
            }
            String bad = AppData.checkContent(e.path, out);
            if (bad != null) {
                cleanStaging();
                Log.w(TAG, "move: " + bad);
                fail(w(MoveWords.NOT_RIGHT, e.path));
                return;
            }
            out.setLastModified(e.mtime);
            staged.add(new String[] {out.getPath(), there.getPath(), e.root + "/" + dest});
            done += e.size;
            say(w(MoveWords.COPYING), e.path, total > 0 ? (int) (done * 100 / total) : 100);
        }
        rewritePaths(staged);
        // the game closed: its files mustn't change while they are compared and replaced
        if (!closeGame()) {
            return;
        }
        // what both apps have
        List<String[]> moves = new ArrayList<>(), conflicts = new ArrayList<>();
        for (String[] s : staged) {
            File have = new File(s[1]);
            if (!have.exists()) {
                moves.add(s);
            } else if (s[2].equals("files/library.txt")) {
                mergeLines(have, new File(s[0]));
                moves.add(s);
            } else if (!AppData.sha256(have).equals(AppData.sha256(new File(s[0])))) {
                conflicts.add(s);
            } // (the same file in both: nothing to do)
        }
        boolean useMoved = true;
        if (!conflicts.isEmpty()) {
            StringBuilder names = new StringBuilder();
            for (int i = 0; i < conflicts.size() && i < 8; i++) {
                File have = new File(conflicts.get(i)[1]), moved = new File(conflicts.get(i)[0]);
                names.append("\n- ").append(conflicts.get(i)[2].replaceFirst("^files/", ""))
                        .append(' ').append(have.lastModified() > moved.lastModified() ? w(MoveWords.HERE_NEWER)
                                : w(MoveWords.THERE_NEWER, fromName));
            }
            if (conflicts.size() > 8) {
                names.append("\n- ").append(w(MoveWords.MORE, conflicts.size() - 8));
            }
            int a = ask(w(MoveWords.BOTH_HEAD), w(MoveWords.BOTH) + names + "\n\n" + w(MoveWords.KEPT),
                    w(MoveWords.USE, fromName), w(MoveWords.KEEP), w(MoveWords.CANCEL));
            if (a == 2 || a < 0) {
                cleanStaging();
                fail(w(MoveWords.CANCELLED));
                return;
            }
            useMoved = a == 0;
        }
        // (opened again while the question stood: a game running now would write its saves and settings over the moved
        // ones. AppData.atStart lets none start since the copy began, and one that waits there is none; before the
        // backup, which has its last save then)
        if (!closeGame()) {
            return;
        }
        say(w(MoveWords.BACKUP_HEAD), w(MoveWords.BACKUP), null);
        AppData.BackupResult b = AppData.backup(this, "before-move-from-" + from);
        if (b.zip == null) {
            cleanStaging();
            Log.w(TAG, "move: " + b.error);
            fail(w(MoveWords.NO_BACKUP));
            return;
        }
        if (useMoved) {
            moves.addAll(conflicts);
        } else if (!conflicts.isEmpty() && !keepAside(conflicts)) {
            cleanStaging();
            fail(w(MoveWords.NOT_KEPT));
            return;
        }
        String text = System.currentTimeMillis() + " " + staged.size(); // (every file checked, as the done screen says)
        if (!AppData.commit(this, moves, "move from " + from, marker(this, from), text)) {
            say(w(MoveWords.UNFINISHED), w(MoveWords.FINISHES, b.zip.getName()), null);
            addButton(w(MoveWords.CLOSE), v -> finish());
            return;
        }
        GameLibrary.choose(this, from); // (the next start plays the release the player came from)
        Log.i(TAG, "move: from " + from + ": " + moves.size() + " files put in place, " + conflicts.size()
                + " both had (" + (useMoved ? "the moved ones" : "this app's") + " used), backup " + b.zip.getName());
        Intent result = new Intent();
        result.putExtra(EXTRA_VERIFIED, true);
        result.putExtra(EXTRA_FILES, staged.size());
        setResult(RESULT_OK, result);
        say(w(MoveWords.MOVED), w(MoveWords.MOVED_HERE, fromName, staged.size())
                + (refused.isEmpty() ? "" : "\n\n" + w(MoveWords.REFUSED, fromName, String.join(", ", refused)))
                + (left.isEmpty() ? "" : "\n\n" + w(MoveWords.LEFT, someOf(left)))
                + "\n\n" + w(MoveWords.KEEP_OLD, fromName), null);
        addButton(w(MoveWords.OPEN), v -> {
            Intent start = new Intent(this, PrepareActivity.class);
            start.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            startActivity(start);
            finish();
        });
        addButton(w(MoveWords.BACK, fromName), v -> finish());
    }

    /** the first eight of those names, and how many more */
    private String someOf(List<String> names) {
        return String.join(", ", names.subList(0, Math.min(8, names.size()))).replaceAll("\\p{Cntrl}", " ")
                + (names.size() > 8 ? ", " + w(MoveWords.MORE, names.size() - 8) : "");
    }

    /** The game closed if it is open, asked first; false when the player cancelled (the move ended, and said so). */
    private boolean closeGame() {
        if (!gone && !gameRunning()) {
            return true;
        }
        int a = ask(w(MoveWords.GAME_OPEN), w(MoveWords.CLOSES), w(MoveWords.GO_ON), w(MoveWords.CANCEL));
        if (a != 0) {
            cleanStaging();
            fail(w(MoveWords.CANCELLED));
            return false;
        }
        killGame();
        return true;
    }

    private void cleanStaging() {
        AppData.deleteTree(AppData.stagingFor(this, "files"));
        AppData.deleteTree(AppData.stagingFor(this, "external"));
    }

    /** The old app's own folder names in the small text files moved (a disc in its folder: library.txt...). */
    private final List<String[]> renamed = new ArrayList<>(); // disc images given names of their own: old, new

    private void rewritePaths(List<String[]> staged) {
        String old = "/" + fromPackage + "/", now = "/" + getPackageName() + "/";
        for (String[] s : staged) {
            File f = new File(s[0]);
            String n = f.getName().toLowerCase(Locale.ROOT);
            if (f.length() > (1 << 20) || !(n.endsWith(".txt") || n.endsWith(".json") || n.endsWith(".ini"))) {
                continue;
            }
            try {
                String text = new String(java.nio.file.Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
                if (text.contains(old)) {
                    String moved = text.replace(old, now);
                    for (String[] r : renamed) {
                        moved = moved.replace(now + "files/" + r[0], now + "files/" + r[1]);
                    }
                    long when = f.lastModified();
                    GameLibrary.writeSmall(f, moved);
                    f.setLastModified(when);
                }
            } catch (Exception e) {
                Log.w(TAG, "move: " + f + " not rewritten: " + e);
            }
        }
    }

    /** library.txt: the moved one becomes both apps' lines (this app's first), so no disc of either is lost. */
    private static void mergeLines(File have, File moved) throws Exception {
        LinkedHashSet<String> lines = new LinkedHashSet<>();
        for (File f : new File[] {have, moved}) {
            for (String l : new String(java.nio.file.Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8)
                    .split("\n")) {
                if (!l.trim().isEmpty()) {
                    lines.add(l);
                }
            }
        }
        StringBuilder out = new StringBuilder();
        for (String l : lines) {
            out.append(l).append('\n');
        }
        GameLibrary.writeSmall(moved, out.toString());
    }

    /** The moved side of the files both had, kept as a backup of its own (the player kept this app's). */
    private boolean keepAside(List<String[]> conflicts) {
        File zip = AppData.freeName(AppData.backupDir(this), "papercut-backup-" + AppData.stamp() + "-moved-from-" + from);
        File part = new File(zip.getPath() + ".part");
        try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(part))) {
            byte[] buffer = new byte[1 << 17];
            for (String[] s : conflicts) {
                out.putNextEntry(new ZipEntry(s[2]));
                try (InputStream in = new FileInputStream(s[0])) {
                    int n;
                    while ((n = in.read(buffer)) > 0) {
                        out.write(buffer, 0, n);
                    }
                }
                out.closeEntry();
            }
        } catch (Exception e) {
            part.delete();
            return false;
        }
        if (AppData.checkZip(part, conflicts.size()) != null || !part.renameTo(zip)) {
            part.delete();
            return false;
        }
        return true;
    }

    private boolean gameRunning() {
        ActivityManager am = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
        List<ActivityManager.RunningAppProcessInfo> procs = am != null ? am.getRunningAppProcesses() : null;
        if (procs != null) {
            for (ActivityManager.RunningAppProcessInfo p : procs) {
                if (p.processName.equals(getPackageName()) && p.pid != Process.myPid()
                        && !AppData.startWaits(this, p.pid)) { // (it waits for this move: no game, nothing to lose)
                    return true;
                }
            }
        }
        return false;
    }

    private void killGame() {
        ActivityManager am = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
        List<ActivityManager.RunningAppProcessInfo> procs = am != null ? am.getRunningAppProcesses() : null;
        if (procs == null) {
            return;
        }
        for (ActivityManager.RunningAppProcessInfo p : procs) {
            if (p.processName.equals(getPackageName()) && p.pid != Process.myPid()) {
                Process.killProcess(p.pid);
                long until = System.currentTimeMillis() + 3000;
                while (new File("/proc/" + p.pid).exists() && System.currentTimeMillis() < until) {
                    try {
                        Thread.sleep(20);
                    } catch (InterruptedException e) {
                        return;
                    }
                }
            }
        }
    }
}
