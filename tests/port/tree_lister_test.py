"""Compiles and runs tests/port/TreeListerTest.java against the Android app's TreeLister.java (a picked folder's listing
when its provider answers in parts, with an error or not at all). Needs a JDK only: $JAVA_HOME's, or the PATH's.

  python tests/port/tree_lister_test.py     (exit 1 on a failed check; 77 without a JDK)
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SOURCES = [os.path.join(REPO, "port/android/app/src/main/java/dev/ttyd/port/TreeLister.java"),
           os.path.join(HERE, "TreeListerTest.java")]


def tool(name):
    home = os.environ.get("JAVA_HOME")
    found = shutil.which(name, path=os.path.join(home, "bin")) if home else None
    return found or shutil.which(name)


def main():
    javac, java = tool("javac"), tool("java")
    if not javac or not java:
        print("tree_lister_test: no JDK found, not run")
        return 77
    with tempfile.TemporaryDirectory() as out:
        if subprocess.call([javac, "-encoding", "UTF-8", "-d", out] + SOURCES) != 0:
            return 1
        return subprocess.call([java, "-cp", out, "dev.ttyd.port.TreeListerTest"])


sys.exit(main())
