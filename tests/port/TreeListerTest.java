package dev.ttyd.port;

import java.util.HashMap;

/**
 * TreeLister on a provider made up here: answers that load in parts, end early, are null, carry an error, refuse or
 * throw. Run by tests/port/tree_lister_test.py (a JDK, nothing else).
 */
public final class TreeListerTest {
    static int checks, bad;

    static void check(boolean ok, String what) {
        checks++;
        if (!ok) {
            bad++;
            System.out.println("FAIL " + what);
        }
    }

    interface Fault {
        /** the answer in place of a (the whole one), the nth time (from 0) this folder is asked for */
        TreeLister.Answer answer(TreeLister.Answer a, int nth);
    }

    /** 30 folders of 40 files, one of them in a folder further down */
    static final class Made implements TreeLister.Source {
        final HashMap<String, Integer> asked = new HashMap<>();
        final HashMap<String, Fault> faults = new HashMap<>();
        TreeLister lister;
        int cancelAt = -1;
        long slept;

        @Override
        public TreeLister.Answer query(String folder) {
            final int nth = asked.merge(folder, 1, Integer::sum) - 1;
            TreeLister.Answer a = new TreeLister.Answer();
            if (folder.equals("root")) {
                for (int i = 0; i < 30; i++) {
                    a.rows.add(new String[] {"d" + i, "folder" + i, "d"});
                }
            } else if (folder.startsWith("deep")) {
                a.rows.add(new String[] {"deep" + (Integer.parseInt(folder.substring(4)) + 1), "down", "d"});
            } else {
                for (int i = 0; i < 40; i++) {
                    a.rows.add(new String[] {folder + "/f" + i, "f\t" + i, ""});
                }
            }
            a.count = a.rows.size();
            if (asked.size() == cancelAt) {
                lister.cancel = true;
            }
            Fault f = faults.get(folder);
            return f != null ? f.answer(a, nth) : a;
        }

        @Override
        public String address(String file) {
            return "content://made/" + file;
        }

        @Override
        public void sleep(long ms) {
            slept += ms;
        }

        @Override
        public void log(String line) {}
    }

    static TreeLister run(Made made, String[] out) {
        TreeLister l = new TreeLister(made);
        made.lister = l;
        try {
            out[0] = l.list("root");
        } catch (RuntimeException e) {
            out[0] = "threw";
        }
        return l;
    }

    static TreeLister.Answer part(TreeLister.Answer a, int rows) {
        while (a.rows.size() > rows) {
            a.rows.remove(a.rows.size() - 1);
        }
        return a;
    }

    /** a fault that passes: the listing is whole; the same one for good: counted, its reason said, the rest listed */
    static void both(String what, int reason, Fault f) {
        String[] out = new String[1];
        Made made = new Made();
        made.faults.put("d3", (a, nth) -> nth < 2 ? f.answer(a, nth) : a);
        TreeLister l = run(made, out);
        check(l.listed == 1200 && l.missed == 0 && l.reason == 0, what + ", passing: " + l.listed + " files");
        made = new Made();
        made.faults.put("d3", f);
        l = run(made, out);
        check(l.listed == 1160 && l.missed == 1 && l.reason == reason,
              what + ", for good: " + l.listed + " files, " + l.missed + " missed, reason " + l.reason);
        check(out[0].split("\n").length == 1160, what + ": the rest is listed");
        made = new Made();
        made.faults.put("root", f);
        l = run(made, out);
        check("threw".equals(out[0]) && l.reason == reason, what + ", the folder itself: not a listing");
    }

    public static void main(String[] args) {
        String[] out = new String[1];
        TreeLister l = run(new Made(), out);
        check(l.listed == 1200 && l.missed == 0 && l.empty == 0 && l.deep == 0, "a whole folder");
        check(out[0].startsWith("f 0\tcontent://made/d0/f0\tfolder0/f 0\n"), "a file's line");

        both("no answer (null)", TreeLister.NO_ANSWER, (a, nth) -> null);
        both("cut short", TreeLister.CUT_SHORT, (a, nth) -> part(a, 4));
        both("an error of the provider's", TreeLister.PROVIDER_ERROR, (a, nth) -> {
            part(a, 4).count = 4;
            a.error = "offline";
            return a;
        });
        both("loading, a page at a time", TreeLister.LOADING, (a, nth) -> {
            part(a, Math.min(40, 4 * nth)).count = a.rows.size();
            a.loading = true;
            return a;
        });
        both("thrown", TreeLister.FAILED, (a, nth) -> {
            throw new IllegalStateException("window");
        });

        // refused: not asked again, the rest listed all the same
        Made made = new Made();
        made.faults.put("d3", (a, nth) -> {
            throw new SecurityException("no grant");
        });
        l = run(made, out);
        check(l.listed == 1160 && l.missed == 1 && l.reason == TreeLister.REFUSED && made.asked.get("d3") == 1, "refused");

        // the provider's process ended half way: null from then on
        made = new Made();
        for (int i = 3; i < 30; i++) {
            made.faults.put("d" + i, (a, nth) -> null);
        }
        l = run(made, out);
        check(l.listed == 120 && l.missed == 27 && l.reason == TreeLister.NO_ANSWER, "ended half way: 120 files, said");
        check(made.slept < 30000, "ended half way: not waited for each");

        // given as empty by a system that couldn't look into it
        made = new Made();
        made.faults.put("d3", (a, nth) -> part(a, 0));
        made.faults.put("d4", (a, nth) -> nth == 0 ? part(a, 0) : a);
        for (String f : new String[] {"d3", "d4"}) {
            final Fault was = made.faults.get(f);
            made.faults.put(f, (a, nth) -> {
                TreeLister.Answer r = was.answer(a, nth);
                r.count = r.rows.size();
                return r;
            });
        }
        l = run(made, out);
        check(l.listed == 1160 && l.empty == 1 && l.missed == 0, "an empty folder is counted, asked twice");

        // folders without an end
        made = new Made();
        made.faults.put("d0", (a, nth) -> {
            part(a, 0).rows.add(new String[] {"deep1", "down", "d"});
            a.count = 1;
            return a;
        });
        l = run(made, out);
        check(l.listed == 1160 && l.deep == 1, "too far down: counted");

        // Cancel
        made = new Made();
        made.cancelAt = 5;
        l = run(made, out);
        check(out[0] == null, "cancelled: no listing");

        System.out.println("tree_lister_test: " + checks + " checks, " + bad + " failed");
        System.exit(bad == 0 ? 0 : 1);
    }
}
