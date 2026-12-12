"""A game that is not released stays out of the mirrors (tools/release/release.py: public_text, public_message,
hidden_from, filter_private, unreleased_problems, lay, laid_problems; docs/android-releases.md, Games that are
not released, and A mirror's main is never rewritten).

The marks are tried on made-up text. Then, where tools/release/unreleased.json names such a game (no mirror has
the file, so there this part is passed over), the checkout's HEAD is filtered as `sync` filters the private
branch, into a repository made for it, and the whole filtered history is looked through: no path of the game,
no commit message and no text file that names it, no mark left. The same is done for the mirror of each game
that has one in unreleased.json: it has that game's files and lines and nothing of the others. And the
history the released games' mirrors share is what the tool before per-game mirrors made of the same commit,
commit for commit. A sync of a mirror that has a main is tried on a small history of its own: main is never
written again, a game is in no commit older than its release, a dropped blob in no commit added. No GitHub is
reached."""
import fnmatch
import importlib.util
import io
import json
import os
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
import time
import unittest
import unittest.mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/release"))
spec = importlib.util.spec_from_file_location("release", ROOT / "tools/release/release.py")
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)

AT = b"@"  # the marks are put together here, so that this file has none

# Every folder this run made, removed once more when the run ends however it ends, and then checked to be gone.
RUN_FOLDERS = []


def temporary(prefix):
    folder = tempfile.mkdtemp(prefix=prefix)
    RUN_FOLDERS.append(folder)
    return folder


def remove(folder):
    """The folder and everything in it, git's objects too: git makes them read-only, and Windows refuses to delete
    a read-only file, so a plain rmtree with ignore_errors left every filtered repository behind (~100 MB each)."""
    def writable(function, path, _):
        os.chmod(path, stat.S_IWRITE)
        function(path)

    if os.path.exists(folder):
        shutil.rmtree(folder, onexc=writable)


class TemporaryTest(unittest.TestCase):
    def test_a_repository_git_made_is_removed_whole(self):
        folder = temporary("unreleased-")
        git = lambda *args: release.run("git", "-c", "user.name=t", "-c", "user.email=t@t", *args, cwd=folder)  # noqa: E731
        git("init", "-q")
        Path(folder, "a.txt").write_text("a\n")
        git("add", "."), git("commit", "-q", "-m", "a"), git("gc", "-q")
        remove(folder)
        self.assertFalse(os.path.exists(folder))


def marked(text):
    return text.replace(b"{begin}", AT + b"private-begin").replace(b"{end}", AT + b"private-end").replace(
        b"{line}", AT + b"private-line").replace(b"{public}", AT + b"public:").replace(b"{public-of}", AT + b"public")


class MarksTest(unittest.TestCase):
    def test_a_region_is_taken_out_with_its_marks(self):
        text = marked(b"one\n    // {begin}\n    hidden();\n    // {end}\ntwo\n")
        self.assertEqual(release.public_text(text), b"one\ntwo\n")

    def test_every_comment_style(self):
        for begin, end in ((b"# {begin}", b"# {end}"), (b"<!-- {begin} -->", b"<!-- {end} -->"), (b"//{begin}", b"//{end}")):
            text = marked(b"a\n" + begin + b"\nx\n" + end + b"\nb\n")
            self.assertEqual(release.public_text(text), b"a\nb\n", begin)

    def test_a_marked_line_is_taken_out(self):
        text = marked(b"keep\nhidden = 1  # {line}\nvalue = 2 // {line}\r\nkeep too\n")
        self.assertEqual(release.public_text(text), b"keep\nkeep too\n")

    def test_the_public_line_stands_in_place_with_its_own_indentation_and_line_end(self):
        text = marked(b"if (a) {\n    // {begin}\n    b || c\n    // {end}\n    // {public}     b\r\n# {public} \n}\n")
        self.assertEqual(release.public_text(text), b"if (a) {\n    b\r\n\n}\n")

    def test_a_mark_inside_a_sentence_is_text(self):
        text = marked(b"# Lines between {begin} and {end} are private; {public} is not at the start here.\n")
        self.assertEqual(release.public_text(text), text)

    def test_marks_out_of_place_are_refused(self):
        for text in (b"// {begin}\nx\n", b"// {end}\n", b"// {begin}\n// {begin}\n// {end}\n// {end}\n"):
            with self.assertRaises(release.Refused):
                release.public_text(marked(text))

    def test_a_binary_file_and_a_file_without_marks_are_left(self):
        binary = marked(b"\0\1// {begin}\n")
        self.assertIs(release.public_text(binary), binary)
        self.assertEqual(release.public_text(b"plain\ntext"), b"plain\ntext")

    def test_the_release_tool_and_its_notes_have_no_mark_of_their_own(self):
        for name in ("tools/release/release.py", "docs/android-releases.md", "tests/release_unreleased_test.py"):
            data = (ROOT / name).read_bytes()
            self.assertEqual(release.public_text(data), data, name)


class MessageTest(unittest.TestCase):
    MENTION = "(?i)secret game"

    def test_a_message_that_names_no_such_game_is_left(self):
        self.assertEqual(release.public_message(b"Fix the menu\n\n- one\n", self.MENTION), b"Fix the menu\n\n- one\n")
        self.assertEqual(release.public_message(b"Secret Game\n", None), b"Secret Game\n")

    def test_one_that_does_is_replaced_by_its_public_part(self):
        message = b"secret game: bots\n\n- details of the Secret Game\n\nPublic: The timer fix\n\n- for every title\n"
        self.assertEqual(release.public_message(message, self.MENTION), b"The timer fix\n\n- for every title\n")

    def test_or_by_a_line_that_says_so(self):
        self.assertEqual(release.public_message(b"Secret Game runs\n", self.MENTION), release.NOT_RELEASED)

    def test_a_public_part_that_names_the_game_is_refused(self):
        with self.assertRaises(release.Refused):
            release.public_message(b"x\n\nPublic: the Secret Game's timer\n", self.MENTION)


class RealMentionTest(unittest.TestCase):
    """tools/release/unreleased.json's words for the games that are not released catch them in any case: a
    message naming one in capitals once passed the check, its rule having had only the lower case. The texts
    they are tried on are that file's own (each game's "caught", and "left" for what must pass), so that this
    file, which the mirrors have, names no game that is not released."""

    def setUp(self):
        path = ROOT / release.UNRELEASED
        if not path.exists():
            self.skipTest("no tools/release/unreleased.json: a mirror, or no game is held back")
        spec = json.loads(path.read_text(encoding="utf-8"))
        mention = release.hidden_from(spec)["mention"]
        if mention is None:
            self.skipTest("unreleased.json names no game: every game is released, no words to catch")
        self.mention = mention.encode()
        self.titles = spec["titles"]

    def test_every_case_of_a_name_is_caught(self):
        for title, entry in self.titles.items():
            self.assertTrue(entry.get("caught"), f"unreleased.json gives no text to try {title}'s words on")
            for text in entry["caught"]:
                self.assertTrue(release.re.search(self.mention, text.encode()), text)

    def test_the_released_and_other_games_are_left(self):
        left = [text.encode() for entry in self.titles.values() for text in entry.get("left", [])]
        for text in [b"Black Ops II", b"Black Ops III", b"black ops 2", b"BO3 zombies", b"BO10", b"drawaway",
                     b"Call of Duty: Black Ops III", b"WaW zombies", b"waw", b"WAW", b"World at War",
                     b"The BO1 PC build links", b"Black Ops 1", b"black ops one", b"Call of Duty: Black Ops", b"Kino der Toten",
                     b"The Ghosts PC build links", b"Call of Duty: Ghosts", b"the IW6 engine"] + left:
            self.assertFalse(release.re.search(self.mention, text), text)


class MirrorMarksTest(unittest.TestCase):
    """Marks that name games: what the mirror that has some of them keeps."""
    TEXT = marked(b"head\n"
                  b"// {begin} alpha\nalpha only\n// {end}\n"
                  b"// {begin} beta\nbeta only\n// {end}\n"
                  b"// {begin}\nlist(alpha, beta)\n// {end}\n"
                  b"// {public}     list()\n"
                  b"// {public-of} alpha:     list(alpha)\n"
                  b"// {public-of} beta:     list(beta)\n"
                  b"x = alpha // {line} alpha\n"
                  b"// {public} x = none\n"
                  b"<!-- {begin} beta -->\n<p>beta</p>\n<!-- {end} -->\n"
                  b"<!-- {public-of} alpha: <p>alpha</p> -->\n"
                  b"tail\n")
    KNOWN = frozenset({"alpha", "beta"})

    def test_the_public_mirrors_have_none_of_them(self):
        self.assertEqual(release.public_text(self.TEXT, frozenset(), self.KNOWN),
                         b"head\n    list()\nx = none\ntail\n")

    def test_a_mirror_has_its_game_and_its_own_public_lines(self):
        self.assertEqual(release.public_text(self.TEXT, frozenset({"alpha"}), self.KNOWN),
                         b"head\nalpha only\n    list(alpha)\nx = alpha\n<p>alpha</p>\ntail\n")
        self.assertEqual(release.public_text(self.TEXT, frozenset({"beta"}), self.KNOWN),
                         b"head\nbeta only\n    list(beta)\nx = none\n<p>beta</p>\ntail\n")

    def test_a_mark_with_no_name_is_in_no_mirror(self):
        text = marked(b"// {begin}\nprivate\n// {end}\nkeep // {line}\n")
        for include in (frozenset(), frozenset({"alpha"}), self.KNOWN):
            self.assertEqual(release.public_text(text, include, self.KNOWN), b"")

    def test_a_region_that_names_two_games_is_in_the_mirror_that_has_both(self):
        text = marked(b"// {begin} alpha beta\nboth\n// {end}\n")
        self.assertEqual(release.public_text(text, frozenset({"alpha"}), self.KNOWN), b"")
        self.assertEqual(release.public_text(text, self.KNOWN, self.KNOWN), b"both\n")

    def test_a_released_game_asks_for_nothing_and_an_unknown_one_is_refused(self):
        released = release.RELEASED[0].encode()
        self.assertEqual(release.public_text(marked(b"// {begin} " + released + b"\nall\n// {end}\n"), frozenset(),
                                             self.KNOWN), b"all\n")
        with self.assertRaises(release.Refused):
            release.public_text(marked(b"// {begin} gamma\nx\n// {end}\n"), frozenset(), self.KNOWN)
        with self.assertRaises(release.Refused):
            release.public_text(marked(b"// {public-of} gamma: x\n"), frozenset(), self.KNOWN)


class HiddenTest(unittest.TestCase):
    SPEC = {"titles": {"alpha": {"paths": ["a/", "shared.c"], "globs": ["a*"], "mention": "Alpha",
                                 "data": {"paths": ["ad/"]}, "published": ["a/notes.md"]},
                       "beta": {"paths": ["b.txt", "shared.c"], "globs": [], "mention": "Beta",
                                "data": {"globs": ["ppc_b*"]}},
                       "gamma": {"paths": ["g.md"]}},
            "published": ["old.txt"]}

    def test_the_public_mirrors_leave_out_every_game(self):
        hidden = release.hidden_from(self.SPEC)
        self.assertEqual(sorted(set(hidden["paths"])), ["a/", "ad/", "b.txt", "g.md", "shared.c"])
        self.assertEqual(sorted(hidden["globs"]), ["a*", "ppc_b*"])
        self.assertEqual(hidden["mention"], "Alpha|Beta")
        self.assertEqual((hidden["include"], hidden["published"]), ([], ["old.txt"]))

    def test_a_mirror_keeps_its_game_and_what_it_shares_but_never_its_game_folders(self):
        hidden = release.hidden_from(self.SPEC, ("alpha",))
        self.assertEqual(sorted(hidden["paths"]), ["ad/", "b.txt", "g.md"])
        self.assertEqual(sorted(hidden["globs"]), ["ppc_b*"])
        self.assertEqual(hidden["mention"], "Beta")
        self.assertEqual(hidden["published"], ["old.txt", "a/notes.md"])
        self.assertEqual(release.hidden_from(self.SPEC, ("alpha", "beta"))["mention"], None)

    def test_a_game_it_does_not_have_is_refused_and_no_game_is_an_account_that_names_nothing(self):
        with self.assertRaises(release.Refused):
            release.hidden_from(self.SPEC, ("delta",))
        nothing = {"paths": [], "globs": [], "mention": None, "published": [], "include": [], "known": []}
        self.assertEqual(release.hidden_from({}), nothing)
        self.assertEqual(release.hidden_from({"titles": {}}), nothing)


def files_of(folder):
    return set(release.run("git", "ls-tree", "-r", "--name-only", "refilter", cwd=folder).splitlines())


def matches(path, paths, globs):
    return any(path == one or path.startswith(one.rstrip("/") + "/") for one in paths) or \
        any(fnmatch.fnmatchcase(path, glob) for glob in globs)


class FilteredHistoryTest(unittest.TestCase):
    # The private commit the released games' mirrors were last synced from with the tool before per-game mirrors.
    BASELINE = "d5438678fb116b0aa44e9a0e2d61f4ca3c4f32d5"

    @classmethod
    def setUpClass(cls):
        cls.spec = json.loads((ROOT / release.UNRELEASED).read_text()) if (ROOT / release.UNRELEASED).exists() else {}
        cls.filter_repo = not subprocess.run(["git", "filter-repo", "--version"], capture_output=True).returncode
        cls.head = release.run("git", "rev-parse", "HEAD", cwd=ROOT)
        cls.public = None

    def wanted(self):
        if not self.spec:
            self.skipTest("no tools/release/unreleased.json: a mirror, or no game is held back")
        if not self.filter_repo:
            self.skipTest("git filter-repo is not installed")

    def filtered(self, commit, include=(), module=release, cleanup=None):
        folder = temporary("unreleased-")
        (cleanup or self.addCleanup)(remove, folder)
        release.run("git", "init", "-q", folder)
        hidden = module.filter_private(folder, commit, ROOT, include) if include else \
            module.filter_private(folder, commit, ROOT)
        return folder, hidden

    def public_mirrors(self):
        """The released games' shared history of HEAD, filtered once for the tests that look at it."""
        if FilteredHistoryTest.public is None:
            FilteredHistoryTest.public = self.filtered(self.head, cleanup=type(self).addClassCleanup)
        return FilteredHistoryTest.public

    def test_a_dry_run_sync_of_this_checkout_has_nothing_of_a_game_that_is_not_released(self):
        self.wanted()
        folder, hidden = self.public_mirrors()
        self.assertEqual(hidden, release.hidden_from(self.spec))
        commits = int(release.run("git", "rev-list", "--count", "refilter", cwd=folder))
        files = files_of(folder)
        self.assertGreater(commits, 900)
        self.assertGreater(len(files), 1000)
        self.assertNotIn(release.UNRELEASED, files)
        self.assertFalse([name for name in files if matches(name, hidden["paths"], hidden["globs"])])
        self.assertEqual(release.unreleased_problems(folder, hidden), [])
        # The files that had marks are there still, as text that passes the project's own check of its tree.
        self.assertIn("runtime/title.h", files)
        print(f"filtered {self.head[:9]}: {commits} commits, {len(files)} files, nothing of {len(hidden['paths'])} "
              f"paths and no mention", file=sys.stderr)

    def test_the_files_a_sync_adds_to_a_main_are_the_filters(self):
        """Trees, which makes the commits a sync adds to a published main, and git filter-repo, which makes a
        first push, give HEAD the same files byte for byte."""
        self.wanted()
        folder, _ = self.public_mirrors()
        maker = release.Trees(folder)
        self.addCleanup(maker.close)
        made = maker.tree(release.run("git", "rev-parse", f"{self.head}^{{tree}}", cwd=folder),
                          release.mirror_rules(self.spec, None))
        self.assertEqual(made, release.run("git", "rev-parse", "refilter^{tree}", cwd=folder))

    def test_the_released_games_mirrors_are_what_the_tool_before_made(self):
        """The commit the four mirrors were synced from, filtered by the release.py of that commit and by this one:
        the same commit, so the same history byte for byte, but for the files of the games released since, which
        the filter now keeps in all of history (World at War's go back before it); and a commit that only names
        marks is not in them, unless a mark of it names a game released since (its marks are then in every mirror,
        docs/android-releases.md)."""
        self.wanted()
        if subprocess.run(["git", "cat-file", "-e", self.BASELINE], cwd=ROOT).returncode:
            self.skipTest(f"{self.BASELINE[:9]} is not in this repository")
        before = Path(temporary("release-before-"))
        self.addCleanup(remove, before)
        archive = subprocess.run(["git", "archive", self.BASELINE, "tools"], cwd=ROOT, capture_output=True, check=True)
        tarfile.open(fileobj=io.BytesIO(archive.stdout)).extractall(before, filter="data")
        loader = importlib.util.spec_from_file_location("release_before", before / "tools/release/release.py")
        old = importlib.util.module_from_spec(loader)
        loader.loader.exec_module(old)
        old_folder, _ = self.filtered(self.BASELINE, module=old)
        made_before = release.run("git", "rev-parse", "refilter", cwd=old_folder)

        folder, _ = self.public_mirrors()
        commit_map = dict(line.split() for line in (Path(folder) / ".git/filter-repo/commit-map").read_text()
                          .splitlines()[1:])
        released_since = set(release.RELEASED) - set(old.GAMES)
        if not released_since:
            self.assertEqual(commit_map[self.BASELINE], made_before)
            self.assertEqual(release.run("git", "merge-base", "--is-ancestor", made_before, "refilter", cwd=folder,
                                         check=False), "")
        # What the baseline's unreleased.json held back for a game released since is all that may differ (its list
        # is one for all its games: each path or glob is the game's whose key it names, as waw/ and ppc_waw*); a file
        # of a game that is still not released fails.
        release.run("git", "fetch", "-q", "--no-tags", old_folder, f"{made_before}:refs/heads/before", cwd=folder)
        changed = release.run("git", "diff", "--name-only", made_before, commit_map[self.BASELINE],
                              cwd=folder).splitlines()
        held = json.loads(release.run("git", "show", f"{self.BASELINE}:{release.UNRELEASED}", cwd=ROOT))
        of_released = [[rule for rule in held[kind] if any(game in rule.lower() for game in released_since)]
                       for kind in ("paths", "globs")]
        self.assertEqual([name for name in changed if not matches(name, *of_released)], [])
        names = release.run("git", "log", "--format=%H", "--grep=^Marks name the game", f"{self.BASELINE}..HEAD",
                            cwd=ROOT).split()
        marks = release.re.compile(r"@(?:private-begin|private-line|public)((?: +[a-z][a-z0-9]*)*)")
        released = set(release.RELEASED)
        names = [commit for commit in names
                 if not any(set(found.split()) & released
                            for found in marks.findall(release.run("git", "show", "--format=", commit, cwd=ROOT)))]
        for commit in names:
            self.assertEqual(commit_map[commit], "0" * 40, f"{commit[:9]} changes the released games' mirrors")
        print(f"{self.BASELINE[:9]} -> {made_before[:9]} by both tools; {len(names)} commit(s) of marks not in "
              "the released games' mirrors", file=sys.stderr)

    def test_each_mirror_of_a_game_that_is_not_released_has_that_game_and_nothing_of_the_others(self):
        self.wanted()
        public_folder, _ = self.public_mirrors()
        public_files = files_of(public_folder)
        titles = {title: entry for title, entry in self.spec["titles"].items() if entry.get("mirror")}
        if not titles:
            self.skipTest("unreleased.json names no game: every game is released and has its mirror among GAMES")
        for title, entry in titles.items():
            with self.subTest(title):
                folder, hidden = self.filtered(self.head, (title,))
                files = files_of(folder)
                own = {name for name in files if matches(name, entry.get("paths", []), entry.get("globs", []))}
                private = set(release.run("git", "ls-tree", "-r", "--name-only", self.head, cwd=ROOT).splitlines())
                self.assertEqual(own, {name for name in private if matches(name, entry.get("paths", []),
                                                                             entry.get("globs", []))})
                # It has what the released games' mirrors have, and its own game's files besides.
                self.assertEqual(files - public_files, own)
                self.assertEqual(public_files - files, set())
                self.assertFalse([name for name in files if matches(name, hidden["paths"], hidden["globs"])])
                self.assertFalse([name for name in files if matches(name, release.TITLE_DATA[0], release.TITLE_DATA[1])])
                self.assertNotIn(release.UNRELEASED, files)
                # No other game's path, word or mark in its whole history.
                self.assertEqual(release.unreleased_problems(folder, hidden), [])
                release.run(sys.executable, "tools/check_no_game_files.py", cwd=folder)
                print(f"{title}'s mirror: {len(files)} files, {len(own)} of its own, nothing of the others",
                      file=sys.stderr)
                # And the files a sync adds to its main (Trees) are the filter's, its own README and all.
                release.Release.own_files(folder, title)
                maker = release.Trees(folder)
                self.addCleanup(maker.close)
                made = maker.tree(release.run("git", "rev-parse", f"{self.head}^{{tree}}", cwd=folder),
                                  release.mirror_rules(self.spec, title))
                self.assertEqual(made, release.run("git", "rev-parse", "refilter^{tree}", cwd=folder))

    def test_the_check_finds_what_a_filter_would_leave(self):
        """unreleased_problems on a small history of its own: a name, a message, a text and a mark."""
        folder = temporary("unreleased-")
        self.addCleanup(remove, folder)
        git = lambda *args: release.run("git", "-c", "user.name=t", "-c", "user.email=t@t", *args, cwd=folder)  # noqa: E731
        git("init", "-q", "-b", "refilter")
        Path(folder, "a.txt").write_text("fine\n")
        git("add", "."), git("commit", "-q", "-m", "first")
        hidden = {"mention": "(?i)secret game", "published": ["old.txt"]}
        self.assertEqual(release.unreleased_problems(folder, hidden), [])
        first = git("rev-parse", "HEAD")
        Path(folder, "old.txt").write_text("the Secret Game, said before\n")
        Path(folder, "b.txt").write_text("one\nthe secret game\n")
        Path(folder, "c.txt").write_bytes(marked(b"# {begin}\n# {end}\n"))
        Path(folder, "secret game.txt").write_text("x\n")
        git("add", "."), git("commit", "-q", "-m", "Secret Game")
        bad = release.unreleased_problems(folder, hidden, first)
        self.assertEqual(len(bad), 4, bad)
        self.assertTrue(any("its message" in line for line in bad), bad)
        self.assertTrue(any(line.startswith("secret game.txt: its name") for line in bad), bad)
        self.assertTrue(any(line.startswith("b.txt:2") for line in bad), bad)
        self.assertTrue(any(line.startswith("c.txt") and "mark" in line for line in bad), bad)
        # With no game that is not released, a mark left is found all the same.
        bad = release.unreleased_problems(folder, release.hidden_from({}))
        self.assertEqual(len(bad), 1, bad)
        self.assertTrue(bad[0].startswith("c.txt") and "mark" in bad[0], bad)

    def test_the_filter_takes_the_marks_out_with_no_unreleased_json(self):
        """filter_private on a small history that has no unreleased.json: a region marked for no game is private
        whatever games there are."""
        if not self.filter_repo:
            self.skipTest("git filter-repo is not installed")
        private, folder = temporary("private-"), temporary("unreleased-")
        self.addCleanup(remove, private)
        self.addCleanup(remove, folder)
        git = lambda *args: release.run("git", "-c", "user.name=t", "-c", "user.email=t@t", *args, cwd=private)  # noqa: E731
        git("init", "-q", "-b", "main")
        Path(private, "notes.md").write_bytes(marked(b"how to run\n<!-- {begin} -->\non this PC only\n<!-- {end} -->\n"))
        Path(private, "run.sh").write_bytes(marked(b"start\nlocal=1  # {line}\n"))
        git("add", "."), git("commit", "-q", "-m", "first")
        release.run("git", "init", "-q", folder)
        with unittest.mock.patch.object(release, "MESSAGE_WITH_NEWLINE", "HEAD"):
            hidden = release.filter_private(folder, git("rev-parse", "HEAD"), private)
        self.assertEqual(release.git_blob(folder, "refilter", "notes.md"), b"how to run\n")
        self.assertEqual(release.git_blob(folder, "refilter", "run.sh"), b"start\n")
        self.assertEqual(release.unreleased_problems(folder, hidden), [])


class SmallHistory(unittest.TestCase):
    """A repository of its own with a branch refilter, its commits all made at one time."""

    def setUp(self):
        self.folder = temporary("published-")
        self.addCleanup(remove, self.folder)
        self.git("init", "-q", "-b", "refilter")

    def git(self, *args):
        environment = {**os.environ, "GIT_AUTHOR_DATE": "1700000000 -0600", "GIT_COMMITTER_DATE": "1700000000 -0600"}
        done = subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args], cwd=self.folder,
                              capture_output=True, env=environment, check=True)
        return done.stdout.decode().strip()

    def commit(self, name, message):
        Path(self.folder, name).write_text(name + "\n")
        self.git("add", ".")
        self.git("commit", "-q", "-m", message)
        return self.git("rev-parse", "HEAD")


class LayTest(unittest.TestCase):
    """lay: a mirror that has a main gets the branch's new commits on it, and nothing of main is written again.

    A private repository of its own, whose unreleased.json names two games, and a mirror's clone; the mirror is
    Modern Warfare 3's, which has neither. Every commit has a second of its own."""
    SECONDS = 1
    SPEC = {"titles": {"alpha": {"paths": ["alpha/"], "mention": "(?i:alpha)"},
                       "beta": {"paths": ["beta.txt"], "mention": "(?i:beta)"}}}

    def setUp(self):
        self.private, self.mirror, self.clock = temporary("private-"), temporary("mirror-"), 1700000000
        self.addCleanup(remove, self.private)
        self.addCleanup(remove, self.mirror)
        self.git("init", "-q", "-b", "main")
        self.git("init", "-q", cwd=self.mirror)

    def git(self, *args, cwd=None, stdin=None, dates=None):
        self.clock += self.SECONDS
        wrote, committed = dates or (self.clock, self.clock)
        environment = {**os.environ, "GIT_AUTHOR_DATE": f"{wrote} -0600", "GIT_COMMITTER_DATE": f"{committed} -0600"}
        done = subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", "-c", "core.autocrlf=false", *args],
                              cwd=cwd or self.private, capture_output=True, env=environment, input=stdin, check=True)
        return done.stdout.decode().strip()

    def commit(self, message, files, dates=None):
        """A private commit that writes `files` ({path: bytes, or None for a file that goes})."""
        for name, data in files.items():
            path = Path(self.private, name)
            if data is None:
                path.unlink()
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
        self.git("add", "-A")
        self.git("commit", "-q", "--allow-empty", "-m", message, dates=dates)
        return self.git("rev-parse", "HEAD")

    def sync(self, public):
        tip = self.git("rev-parse", "main")
        self.git("fetch", "-q", self.private, "+refs/heads/main:refs/heads/private-android", cwd=self.mirror)
        laid = release.lay(self.mirror, tip, public, "mw3")
        if public:
            self.git("merge-base", "--is-ancestor", public, laid["tip"], cwd=self.mirror)  # raises when it is not
        self.assertEqual(release.laid_problems(self.mirror, public, laid["added"]), ([], unittest.mock.ANY))
        return laid

    def made(self, tip):
        """{subject: commit} of the mirror's history."""
        lines = self.git("log", "--format=%H %s", tip, cwd=self.mirror).splitlines()
        return {line.split(" ", 1)[1]: line.split(" ", 1)[0] for line in lines}

    def files(self, commit):
        return set(self.git("ls-tree", "-r", "--name-only", commit, cwd=self.mirror).splitlines())

    def text(self, commit, path):
        return release.git_blob(self.mirror, commit, path)

    def begin(self):
        """Two commits, synced: the main the tests go on from."""
        self.commit("first", {
            release.UNRELEASED: json.dumps(self.SPEC).encode(), "core.txt": b"one\n", "alpha/a.txt": b"a\n",
            "beta.txt": b"b\n", "README.md": b"read\n",
            "shared.c": marked(b"common();\n// {begin} alpha\nfirst_game();\n// {end}\n"
                               b"// {begin} beta\nsecond_game();\n// {end}\n")})
        self.commit("second", {"core.txt": b"two\n"})
        return self.sync("")["tip"]

    def release_alpha(self):
        """A branch begun before the release and merged after it, the release (the game is then one of RELEASED,
        as when its entry moves into GAMES), and a commit after."""
        released = unittest.mock.patch.object(release, "RELEASED", (*release.RELEASED, "alpha"))
        released.start()
        self.addCleanup(released.stop)
        self.git("checkout", "-q", "-b", "side")
        self.commit("alpha work\n\nPublic: side work", {"alpha/a.txt": b"a2\n", "side.txt": b"side\n"})
        self.git("checkout", "-q", "main")
        spec = {"titles": {"beta": self.SPEC["titles"]["beta"]}}
        self.commit("alpha is released", {release.UNRELEASED: json.dumps(spec).encode(), "core.txt": b"three\n"})
        self.git("merge", "-q", "--no-ff", "-m", "Merge side", "side")
        self.commit("after", {"core.txt": b"four\n"})

    def test_a_first_sync_has_no_game_that_is_not_released(self):
        main = self.begin()
        self.assertEqual(self.git("log", "--format=%s", main, cwd=self.mirror).splitlines(), ["second", "first"])
        self.assertEqual(self.files(main), {"core.txt", "README.md", "shared.c"})
        self.assertEqual(self.text(main, "shared.c"), b"common();\n")

    def test_nothing_new_is_nothing_to_push(self):
        main = self.begin()
        laid = self.sync(main)
        self.assertEqual((laid["tip"], laid["added"], laid["only"], laid["joined"]), (main, [], [], False))

    def test_a_game_released_since_does_not_rewrite_main_and_is_in_no_commit_older_than_its_release(self):
        main = self.begin()
        before = self.git("rev-list", main, cwd=self.mirror).split()
        self.release_alpha()
        laid = self.sync(main)
        self.assertFalse(laid["only"] or laid["joined"])
        # A fast-forward: main's commits are the oldest of the result, each as it was.
        after = self.git("rev-list", "--topo-order", laid["tip"], cwd=self.mirror).split()
        self.assertEqual(after[-len(before):], before)
        self.assertEqual(len(after), len(before) + 4)
        made = self.made(laid["tip"])
        # The commits main has, and the branch's commit made before the release: nothing of the game.
        for subject in ("first", "second", "side work"):
            self.assertFalse([name for name in self.files(made[subject]) if name.startswith("alpha/")], subject)
            self.assertEqual(self.text(made[subject], "shared.c"), b"common();\n", subject)
        self.assertIn("side.txt", self.files(made["side work"]))
        # From the commit that released it on, its files and lines; a commit that named it has its public message.
        for subject, text in (("alpha is released", b"a\n"), ("Merge side", b"a2\n"), ("after", b"a2\n")):
            self.assertEqual(self.text(made[subject], "alpha/a.txt"), text, subject)
            self.assertEqual(self.text(made[subject], "shared.c"), b"common();\nfirst_game();\n", subject)
        self.assertEqual(self.git("rev-list", "--parents", "-n", "1", made["Merge side"], cwd=self.mirror).split()[1:],
                         [made["alpha is released"], made["side work"]])
        self.assertEqual(self.git("rev-parse", f"{made['side work']}~1", cwd=self.mirror), main)

    def test_a_game_that_is_not_released_is_in_no_commit(self):
        main = self.begin()
        self.release_alpha()
        self.commit("beta work", {"beta.txt": b"b2\n"})
        self.commit("more", {"core.txt": b"five\n", "README.md": b"read on\n"})
        tip = self.sync(main)["tip"]
        for commit in self.git("rev-list", tip, cwd=self.mirror).split():
            files = self.files(commit)
            self.assertFalse({"beta.txt", release.UNRELEASED} & files, commit)
            self.assertNotIn(b"second_game", self.text(commit, "shared.c"), commit)
        # A commit that changes nothing in the mirror is not in it.
        self.assertNotIn("beta work", self.made(tip))
        self.assertEqual(self.git("rev-list", "--count", f"{main}..{tip}", cwd=self.mirror), "5")

    def test_a_dropped_blob_is_in_no_commit_added_and_one_that_is_published_is_said(self):
        main = self.begin()
        self.commit("a note", {"note.md": b"says too much\n"})
        self.commit("the note again", {"note.md": b"says enough\n", "core.txt": b"three\n"})
        blob = self.git("rev-parse", "main~1:note.md")
        with unittest.mock.patch.object(release, "DROPPED_BLOBS", [blob]):
            laid = self.sync(main)
            made = self.made(laid["tip"])
            self.assertNotIn("a note", made)
            self.assertEqual(self.files(made["the note again"]), {"core.txt", "README.md", "shared.c", "note.md"})
            self.assertEqual(self.text(laid["tip"], "note.md"), b"says enough\n")
            objects = self.git("rev-list", "--objects", laid["tip"], cwd=self.mirror)
            self.assertNotIn(blob, objects)
            self.assertEqual(release.published_problems(self.mirror, laid["tip"]), [])
        # Synced before the blob was dropped, it is in main; the check of a commit finds it, and sync says so.
        leaked = self.sync(main)
        note = self.made(leaked["tip"])["a note"]
        with unittest.mock.patch.object(release, "DROPPED_BLOBS", [blob]):
            bad, _ = release.laid_problems(self.mirror, main, leaked["added"])
            self.assertEqual(bad, [f"commit {note[:9]}: note.md: a blob that is dropped"])
            said = release.published_problems(self.mirror, leaked["tip"])
            self.assertEqual(len(said), 1, said)
            self.assertIn(note[:7], said[0])
            # The next sync goes on from that main all the same, and what it adds has no such blob.
            self.commit("later", {"core.txt": b"four\n"})
            later = self.sync(leaked["tip"])
            self.assertEqual(self.git("rev-parse", f"{later['tip']}~1", cwd=self.mirror), leaked["tip"])

    def test_a_main_synced_from_another_branch_is_joined_once_and_gone_on_from(self):
        main = self.begin()
        tree = self.git("rev-parse", f"{main}^{{tree}}", cwd=self.mirror)
        other = self.git("commit-tree", tree, "-p", main, "-m", "from another branch", cwd=self.mirror)
        self.commit("third", {"core.txt": b"three\n"})
        laid = self.sync(other)
        self.assertEqual((laid["only"], laid["joined"]), ([other], True))
        third = self.made(laid["tip"])["third"]
        self.assertEqual(self.git("rev-list", "--parents", "-n", "1", laid["tip"], cwd=self.mirror).split()[1:],
                         [other, third])
        self.assertEqual(self.git("rev-parse", f"{third}~1", cwd=self.mirror), main)
        self.assertEqual(self.text(laid["tip"], "core.txt"), b"three\n")
        self.assertEqual(self.sync(laid["tip"]), {"tip": laid["tip"], "added": [], "only": [], "joined": False})
        self.commit("fourth", {"core.txt": b"four\n"})
        again = self.sync(laid["tip"])
        # What the join took in is no news the next time.
        self.assertEqual((len(again["added"]), again["only"], again["joined"]), (1, [], False))
        self.assertEqual(self.git("rev-parse", f"{again['tip']}~1", cwd=self.mirror), laid["tip"])

    def test_a_branch_that_has_mains_changes_again_is_refused_and_one_change_made_public_ahead_is_joined(self):
        main = self.begin()
        tree = self.git("rev-parse", f"{main}^{{tree}}", cwd=self.mirror)
        # Main's two last commits were made of commits the branch has not; it has the same changes (author, date
        # and message) in commits of its own, as after a rebase.
        one = self.git("commit-tree", tree, "-p", main, "-m", "third", cwd=self.mirror, dates=(1600000001, 1600000500))
        two = self.git("commit-tree", tree, "-p", one, "-m", "fourth", cwd=self.mirror, dates=(1600000002, 1600000501))
        self.commit("third", {"core.txt": b"three\n"}, dates=(1600000001, 1600000900))
        self.commit("fourth", {"core.txt": b"four\n"}, dates=(1600000002, 1600000901))
        with self.assertRaises(release.Refused) as refused:
            self.sync(two)
        self.assertIn("rebased", str(refused.exception))
        self.assertIn(f"{one[:9]}, {two[:9]}", str(refused.exception))
        laid = self.sync(one)
        self.assertEqual((laid["only"], laid["joined"]), ([one], True))

    def test_a_first_push_has_a_game_in_no_commit_older_than_its_release(self):
        """With no main (a first push, or a private mirror replaced) every commit is made by its own rules too."""
        self.begin()
        self.release_alpha()
        laid = self.sync("")
        made = self.made(laid["tip"])
        self.assertEqual(self.git("rev-list", "--count", "--max-parents=0", laid["tip"], cwd=self.mirror), "1")
        for subject in ("first", "second", "side work"):
            self.assertFalse([name for name in self.files(made[subject]) if name.startswith("alpha/")], subject)
            self.assertEqual(self.text(made[subject], "shared.c"), b"common();\n", subject)
        self.assertEqual(self.text(made["after"], "alpha/a.txt"), b"a2\n")

    def private_region(self, spec):
        """Every game is released (`spec`: the unreleased.json that names none, or None for the file gone): what
        is marked for no game is in no commit, added to a main or pushed first, and the check finds it."""
        main = self.begin()
        released = unittest.mock.patch.object(release, "RELEASED", (*release.RELEASED, "alpha", "beta"))
        released.start()
        self.addCleanup(released.stop)
        self.commit("the last game is released", {release.UNRELEASED: spec})
        self.commit("local notes", {
            "notes.md": marked(b"how to run\n<!-- {begin} -->\nX:\\example\\run\\ on this PC\n<!-- {end} -->\n"),
            "run.sh": marked(b"start\nlocal=1  # {line}\n")})
        for laid in (self.sync(main), self.sync("")):
            tip = laid["tip"]
            self.assertEqual(self.text(tip, "notes.md"), b"how to run\n")
            self.assertEqual(self.text(tip, "run.sh"), b"start\n")
            self.assertNotIn(release.UNRELEASED, self.files(tip))
            # The released games' own lines and files are there, their marks gone.
            self.assertEqual(self.text(tip, "shared.c"), b"common();\nfirst_game();\nsecond_game();\n")
            self.assertLessEqual({"beta.txt", "alpha/a.txt"}, self.files(tip))
            self.assertNotIn(b"X:\\example", self.git("log", "-p", tip, cwd=self.mirror).encode())
        # The private tree as it is, checked by the rules of no game: both marks are found.
        raw = self.git("commit-tree", "private-android^{tree}", "-m", "as it is", cwd=self.mirror)
        rules = release.mirror_rules(release.unreleased(self.mirror, "private-android"), "mw3")
        bad, _ = release.laid_problems(self.mirror, "", [(raw, rules)])
        for name in ("notes.md", "run.sh"):
            self.assertTrue(any(line.startswith(name) and "mark" in line for line in bad), bad)

    def test_with_every_game_released_what_is_marked_for_no_game_stays_private(self):
        self.private_region(b'{"titles": {}}')

    def test_with_no_unreleased_json_what_is_marked_for_no_game_stays_private(self):
        self.private_region(None)

    def test_a_commit_main_has_under_another_message_is_not_added_again(self):
        self.commit("first", {release.UNRELEASED: json.dumps(self.SPEC).encode(), "core.txt": b"one\n"})
        self.commit("names alpha", {"core.txt": b"two\n"})
        main = self.sync("")["tip"]
        self.assertEqual(self.git("log", "-1", "--format=%B", main, cwd=self.mirror),
                         release.NOT_RELEASED.decode().strip())
        self.commit("third", {"core.txt": b"three\n"})
        laid = self.sync(main)
        self.assertEqual(len(laid["added"]), 1)
        self.assertEqual(self.git("rev-parse", f"{laid['tip']}~1", cwd=self.mirror), main)

    def test_the_check_finds_what_a_commit_must_not_have(self):
        main = self.begin()
        self.commit("third", {"core.txt": b"three\n", "big.bin": b"\0" * 64})
        laid = self.sync(main)
        rules = release.mirror_rules({"titles": {"gamma": {"paths": ["core.txt"], "mention": "third|common"}}}, "mw3")
        with unittest.mock.patch.object(release, "LARGEST_BLOB", 32):
            bad, largest = release.laid_problems(self.mirror, main, [(commit, rules) for commit, _ in laid["added"]])
        commit = laid["tip"][:9]
        self.assertEqual(largest, 64)
        self.assertEqual(sorted(bad), sorted([
            f"commit {commit}: its message", f"commit {commit}: core.txt: a path the mirror does not have",
            "big.bin: a blob of 0 MB"]))
        # A file main has already is not read again; a commit checked with no main behind it is read whole.
        bad, _ = release.laid_problems(self.mirror, "", [(commit, rules) for commit, _ in laid["added"]])
        self.assertTrue(any(line.startswith("shared.c:1") for line in bad), bad)


class LaySameSecondTest(LayTest):
    """The same, with every commit made in one second: a commit is then known by its message too."""
    SECONDS = 0


class SquashTest(SmallHistory):
    """squash: a mirror in SQUASHED gets refilter's tree as one commit, never refilter's history."""

    def test_a_first_push_is_one_commit_of_its_own(self):
        self.commit("a", "names a private path")
        self.commit("b", "the tip")
        root = release.squash(self.folder, "")
        self.assertEqual(self.git("rev-list", "--count", root), "1")
        self.assertEqual(self.git("log", "-1", "--format=%B", root), "Initial commit")
        who = "--format=%an %ae %ad %cn %ce %cd"
        self.assertEqual(self.git("log", "-1", who, root), self.git("log", "-1", who, "refilter"))
        self.assertEqual(self.git("rev-parse", f"{root}^{{tree}}"), self.git("rev-parse", "refilter^{tree}"))

    def test_a_sync_is_one_commit_on_main_with_the_tips_message(self):
        self.commit("a", "first")
        main = release.squash(self.folder, "")
        self.commit("b", "second")
        self.commit("c", "third")
        tip = release.squash(self.folder, main)
        self.assertEqual(self.git("rev-list", "--parents", "-n", "1", tip).split(), [tip, main])
        self.assertEqual(self.git("log", "-1", "--format=%B", tip), "third")
        self.assertEqual(self.git("rev-parse", f"{tip}^{{tree}}"), self.git("rev-parse", "refilter^{tree}"))

    def test_the_same_tree_is_nothing_to_push(self):
        self.commit("a", "first")
        main = release.squash(self.folder, "")
        self.assertEqual(release.squash(self.folder, main), main)


class StaleFilterRepoMarkerTest(SmallHistory):
    """git filter-repo asks "Treat this run as a continuation of filtering in the previous run (Y/N)?" in a clone it ran
    in over a day ago, and a script cannot answer: the sync of 4 December ended on EOF in the Ghosts mirror's clone
    (own_files), the one clone the sync filters again without filter_private, which clears what filter-repo kept."""

    def stale_marker(self):
        marker = Path(self.folder, ".git", "filter-repo", "already_ran")
        marker.parent.mkdir(parents=True, exist_ok=True)
        marker.write_text("")
        two_days_ago = time.time() - 2 * 86400
        os.utime(marker, (two_days_ago, two_days_ago))
        return marker

    def test_what_an_earlier_run_kept_is_forgotten_and_nothing_kept_is_no_error(self):
        marker = self.stale_marker()
        release.forget_filter_repo_state(self.folder)
        self.assertFalse(marker.parent.exists())
        release.forget_filter_repo_state(self.folder)

    def test_a_mirror_filtered_two_days_ago_is_filtered_again_with_no_question(self):
        if subprocess.run(["git", "filter-repo", "--version"], capture_output=True).returncode:
            self.skipTest("git filter-repo is not installed")
        ghosts, other = release.GAMES["ghosts"][1], release.GAMES["mw2"][1]
        for name in (ghosts, other, release.RECOMPS["ghosts"], release.RECOMPS["mw2"], "core.txt"):
            self.commit(name, f"add {name}")
        marker = self.stale_marker()
        real = release.run

        def with_no_terminal(*command, **keywords):
            # What filter-repo's question reads is the standard input: closed, it ends on EOF as it did in the sync.
            return real(*command, **{"stdin": b"", **keywords})

        with unittest.mock.patch.object(release, "run", with_no_terminal):
            release.Release.own_files(self.folder, "ghosts")
        self.assertEqual(set(self.git("ls-tree", "-r", "--name-only", "refilter").splitlines()),
                         {"README.md", ".recomp.json", "core.txt"})
        self.assertGreater(marker.stat().st_mtime, time.time() - 3600)  # the run's own mark, made now


if __name__ == "__main__":
    # A failure, an error or Ctrl-C (KeyboardInterrupt goes through the finally) still removes what the run made;
    # only a process killed from outside can leave a folder behind.
    try:
        result = unittest.main(exit=False).result
    finally:
        for folder in RUN_FOLDERS:
            try:
                remove(folder)
            except OSError as error:
                print(f"{folder}: {error}", file=sys.stderr)
    left = [folder for folder in RUN_FOLDERS if os.path.exists(folder)]
    if left:
        sys.exit(f"left behind: {left}")
    print(f"{len(RUN_FOLDERS)} temporary folders made and removed", file=sys.stderr)
    sys.exit(not result.wasSuccessful())
