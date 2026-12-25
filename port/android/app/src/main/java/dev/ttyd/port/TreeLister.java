package dev.ttyd.port;

import java.util.ArrayList;

/**
 * A picked folder's files, asked of its provider a folder at a time (TtydActivity.listTree). Nothing of Android's in
 * here: tests/port/TreeListerTest.java runs it on a provider made up in the test. Any of the answers can fail, come in
 * parts or lack rows: a folder is asked for again, and one that gives no whole answer is counted with the reason, so a
 * listing never ends with a few files and nothing said.
 */
final class TreeLister {
    // why a folder gave no whole answer (shown to the player as "reason N"; 0: none)
    static final int NO_ANSWER = 1, LOADING = 2, CUT_SHORT = 3, PROVIDER_ERROR = 4, REFUSED = 5, FAILED = 6, TOO_MANY = 7;
    static final int MAX_DEPTH = 8; // (as the desktop's walk, remake_music_pc.c DEPTH)
    static final int MAX_CHARS = 32 << 20;

    /** a folder's answer: its rows (id, name, "d" for a folder), how many it says it has, and what it says of itself */
    static final class Answer {
        final ArrayList<String[]> rows = new ArrayList<>();
        int count;
        boolean loading;
        String error;
    }

    interface Source {
        /** the folder's answer now, null when the provider gives none; may throw */
        Answer query(String folder);

        /** the address a file is opened by */
        String address(String file);

        void sleep(long ms);

        void log(String line);
    }

    volatile int listed; // files so far
    volatile boolean cancel;
    volatile int missed; // folders without a whole answer
    volatile int empty; // folders that said they have nothing, twice
    volatile int deep; // folders too far down, not looked into
    volatile int reason; // the first one missed

    private final Source source;

    TreeLister(Source source) {
        this.source = source;
    }

    /** a line a file: name, tab, address, tab, path under the folder; null: cancelled. Throws when the folder itself
     * can't be read */
    String list(String folder) {
        listed = missed = empty = deep = reason = 0;
        StringBuilder out = new StringBuilder();
        walk(folder, "", 0, out);
        return cancel ? null : out.toString();
    }

    private void miss(int why) {
        missed++;
        if (reason == 0) {
            reason = why;
        }
    }

    private void walk(String folder, String prefix, int depth, StringBuilder out) {
        ArrayList<String[]> rows = rowsOf(folder, depth);
        if (rows == null) {
            return;
        }
        for (String[] row : rows) {
            if (cancel) {
                return;
            }
            if (out.length() >= MAX_CHARS) {
                if (reason != TOO_MANY) {
                    source.log("cut at 32 MB of names after " + listed + " files");
                    missed++;
                    reason = TOO_MANY;
                }
                return;
            }
            if (row[0] == null || row[1] == null) {
                continue;
            }
            final String clean = row[1].replace('\t', ' ').replace('\n', ' ');
            if ("d".equals(row[2])) {
                if (depth < MAX_DEPTH) {
                    walk(row[0], prefix + clean + "/", depth + 1, out);
                } else {
                    deep++;
                }
                continue;
            }
            out.append(clean).append('\t').append(source.address(row[0])).append('\t').append(prefix).append(clean)
                .append('\n');
            listed++;
        }
    }

    // the folder's rows, read whole before any folder in it is opened; null: no whole answer (counted), or cancelled
    private ArrayList<String[]> rowsOf(String folder, int depth) {
        int why = NO_ANSWER, failed = 0, nothing = 0;
        String said = "";
        for (int i = 0; i < 60 && !cancel; i++) {
            RuntimeException thrown = null;
            Answer a = null;
            try {
                a = source.query(folder);
            } catch (RuntimeException e) {
                thrown = e;
            }
            boolean wait = false;
            if (thrown != null) {
                why = thrown instanceof SecurityException ? REFUSED : FAILED;
                said = thrown.toString();
            } else if (a == null) {
                why = NO_ANSWER;
                said = "null";
            } else if (a.loading) { // (its first page, the rest on its way: asked again until it is all there)
                why = LOADING;
                said = "still loading, " + a.rows.size() + " rows";
                wait = true;
            } else if (a.error != null) {
                why = PROVIDER_ERROR;
                said = a.error;
            } else if (a.rows.size() < a.count) {
                why = CUT_SHORT;
                said = a.rows.size() + " of " + a.count + " rows";
            } else if (a.rows.isEmpty() && nothing++ == 0) {
                // (a folder the system couldn't look into is given as an empty one by some versions: asked once more)
                source.sleep(100);
                continue;
            } else {
                if (a.rows.isEmpty()) {
                    empty++;
                }
                return a.rows;
            }
            if (!wait && (why == REFUSED || ++failed >= 4 || missed >= 5)) {
                break; // (many folders without an answer: the later ones aren't waited for)
            }
            source.sleep(wait ? 250L : 150L * failed);
        }
        if (cancel) {
            return null;
        }
        source.log("no whole answer for a folder after " + listed + " files (" + said + "): " + folder);
        miss(why);
        if (depth == 0) {
            throw new IllegalStateException("no whole answer for the folder itself: " + said);
        }
        return null;
    }
}
