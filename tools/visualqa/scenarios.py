"""The standard scenarios: what each title is asked to do while it is recorded.

A scenario starts one title, loads a level or a match from the console
(`MW2_CONSOLE`), and walks the player through it with a pad script
(`MW2_INPUT_SCRIPT`) for a fixed time. The suite is one campaign level and
one match for every title, and Survival where the title has it;
`visualqa.py suite` runs them all.

A scenario is calm, a fight, or calm and then a fight. Shots, sparks and
explosions light patches of the picture for single frames, which is what a
flickering shadow does too, so the single-frame checks judge the calm part
alone: a match is walked through empty first, and its bots join (and the
player fires) from `combat_from`.
"""
from dataclasses import dataclass, field

# The disc images a game is played from, by the names they have had in a
# phone's Download folder; the first one there is used.
DISC_IMAGES = {
    "mw2": ["mw2.iso", "Call of Duty - Modern Warfare 2.iso"],
    "mw3": ["mw3.iso", "Call of Duty - Modern Warfare 3.iso"],
    "cod4": ["Call of Duty 4 - Modern Warfare (USA, Europe).iso", "cod4.iso"],
    "aw": ["Call of Duty - Advanced Warfare (USA, Europe) (En,Fr,De,Es,It,Pl,Ru) (Game Disc).iso", "aw.iso"],
    "waw": ["Call of Duty - World at War (USA, Europe).iso", "waw.iso"],
    "bo1": ["Call of Duty - Black Ops (USA, Europe).iso", "bo1.iso"],
    "ghosts": ["Call of Duty - Ghosts (USA, Europe) (Disc 1) (Game Disc).iso", "ghosts.iso"],
}

# The folder in a phone's storage each game's test files are pushed to once: the owner's installed app and its
# folders are never read (`visualqa.py --owner-files` says otherwise, for a run the owner asked for). A game's
# folder has its two executables (`<game>/tu0/default.xex`, `default_mp.xex` of a set-up checkout). Advanced
# Warfare's install is the owner's and eleven gigabytes; its folder also has the install disc's two packages
# (`aw/install/content/.../00000002/*`), and the game is played from the Game Disc's image like the others.
TEST_FILES = {
    "mw3": "/sdcard/Download/visualqa-mw3",
    "mw2": "/sdcard/Download/visualqa-mw2",
    "cod4": "/sdcard/Download/visualqa-cod4",
    "aw": "/sdcard/Download/visualqa-aw",
    # World at War has no owner's app to read: its two executables (`waw/tu0/default.xex`,
    # `default_mp.xex` of a set-up checkout) are pushed here once.
    "waw": "/sdcard/Download/visualqa-waw",
    # Black Ops has no owner's app to read: the folder has its two executables
    # (`bo1/tu0/default.xex`, `default_mp.xex` of a set-up checkout) and no packages.
    "bo1": "/sdcard/Download/visualqa-bo1",
    # Ghosts has no owner's app to read: the folder has its two executables (`ghosts/tu0/default.xex`,
    # `default_mp.xex` of a set-up checkout) and the install disc's package
    # (`ghosts/install/content/.../00000002/*`), lent to the test app as Advanced Warfare's are.
    "ghosts": "/sdcard/Download/visualqa-ghosts",
}

# The devices the suite runs on: the name of each one's lock, and its serial.
DEVICES = {
    "thor": "f4ecf93d",  # AYN Thor, Adreno 740, 120 Hz
    "flip": "f315edc9",  # Retroid Pocket Flip 2, Adreno 650, 60 Hz
}


def walk(start, end, fire_from=None, rest=0.0):
    """A pad script that walks and turns from `start` to `end` seconds, and fires from `fire_from`.

    Forward for 2.4 s of every 3, a turn between (left and right by turns of
    unequal length, so the path does not close on itself), a sidestep and a
    jump now and then, and in a fight a burst of fire every twelve seconds:
    enough to load new parts of a level, cross lit and shadowed ground and
    draw the weapon's effects. With `rest` the player stands that long after
    every twelve seconds of it: a shadow that flickers is seen best in a
    view that does not move.
    """
    turns = ("rx+:0.25", "rx-:0.5", "rx-:0.35", "rx-:0.35", "rx-:0.5", "rx-:0.25", "rx+:0.5", "rx+:0.25",
             "rx-:0.35", "rx+:0.5", "rx+:0.5", "rx+:0.25")
    entries = []
    step = 0
    at = float(start)
    while at + 3.0 <= end:
        entries.append(f"{at:.1f}:ly+:2.4")
        entries.append(f"{at + 2.5:.1f}:{turns[step % len(turns)]}")
        if fire_from is not None and at >= fire_from and step % 4 == 1:
            entries.append(f"{at + 1.0:.1f}:rt:0.4")
        if step % 7 == 4:
            entries.append(f"{at + 0.5:.1f}:lx+:1.2")
        if step % 9 == 6:
            entries.append(f"{at + 0.2:.1f}:a")
        at += 3.0
        step += 1
        if rest and step % 4 == 0:
            at += rest
    return ",".join(entries)


@dataclass
class Step:
    """One press, or a few, of a menu path, made when the screen shows what the step waits for.

    `wait` is a phrase the screen must show first (screen.shows: `!phrase` for one it must not, `a|b` for either),
    `send` a live script (times from the moment the game reads it), `settle` the seconds to let the menu answer,
    `only_if` a phrase the screen must show now for the step to be made at all (a menu that only a first run
    has), `after` an earlier step that must have been made, `timeout` the seconds the wait may take before the run fails with this step's name."""
    name: str
    send: str = ""
    wait: str = ""
    timeout: float = 30.0
    settle: float = 1.0
    only_if: str = ""
    # The name of an earlier step that must have been made, for the steps that follow a step that only_if chose.
    after: str = ""
    # With `only_if`: the most times the step is made in a row, while the screen shows it.
    repeat: int = 1
    # The step that starts the level: the level is the next `in play at` of the log after it (a title's own lobby
    # is not always one: the zombies' is not on a Flip 2).
    starts_level: bool = False
    # The step that begins play: the run is judged as play from the second the game read its live script (a slow
    # phone's menu seconds are never measured as play).
    begins_play: bool = False
    # What the screen must show once the step has been made (the same phrases as `wait`), within `passed_timeout`
    # seconds: a step whose menu is not left stops the script, and the report names `fail` (the step's name when
    # empty), not "a step did not come".
    passed: str = ""
    passed_timeout: float = 30.0
    fail: str = ""


@dataclass
class Scenario:
    name: str
    game: str                 # mw2, mw3, cod4, aw
    title: str                # CAMPAIGN or MULTIPLAYER: which of the app's two titles
    seconds: int              # the run's length (MW2_RUN_SECONDS)
    console: str              # MW2_CONSOLE
    inputs: str               # MW2_INPUT_SCRIPT up to play; the walk is added from `play_from`
    play_from: float          # seconds of the run from which the picture is judged as play
    what: str                 # a line for the report
    # Seconds of the run from which there is a fight on screen; None for a scenario that stays calm.
    combat_from: float = None
    options: dict = field(default_factory=dict)
    # Seconds of play (from the log's "in play at") after which the level is over by its own design
    # and what the screen shows is no longer judged; None for a level that lasts the run.
    over_after: float = None
    # Seconds the player stands still after every twelve of walking.
    rest: float = 0.0

    # An app that is already set up (Black Ops III builds its game code on the phone in minutes, from a disc
    # and map packs): the run neither installs nor removes it, and only sets the preferences that keep the
    # help and the touch controls out of the picture.
    prepared: bool = False
    # The display name of the content package a map is (the Giant is a pack's); without it on the phone the
    # scenario is skipped, not failed: the map is not in the game's menu.
    needs_pack: str = None
    # A level that loads when it loads (the zombies' maps take 53 to 105 s, by what the phone has already
    # compiled) and ends when the player goes down: its walk starts, and the picture is judged, from the
    # log's own "in play at" of the level, `level` counting those lines from 0 (the title's lobby is the
    # first). The walk is a live script (MW2_INPUT_LIVE), written once the level is in play; `inputs` are only
    # the menus before it. `level_skips` are its opening film's, `level_walk_from` the seconds after the
    # level's start at which the player stands in it, `combat_after` those after which zombies are on screen.
    level: int = None
    level_skips: str = "0:a,3:a"
    level_walk_from: float = 8.0
    combat_after: float = None
    # It rains on the map: a drop close to the camera is a bar of one frame (Thresholds.streak_wide).
    rain: bool = False
    # The map shows a frame of another view now and then, on the PC build as well (Thresholds.view_jump_share).
    view_jumps: bool = False
    # The map has a wall built of blocks a block's size: a lattice that moves with the picture is the wall
    # (Thresholds.block_wall_moved), one that stands on the frame's grid is judged as anywhere else.
    block_wall: bool = False
    # Why the scenario cannot yet start what it names: it is skipped and says so, never run to a pass that
    # looked at a menu.
    blocked: str = None
    # The menus before the level, as steps that wait for the screen (`Step`); empty for a scenario whose
    # `inputs` by the clock are enough. With steps the level is the `in play at` after the step that starts it
    # (`level` is set to its number for the checks, from the run).
    steps: tuple = ()

    def judged_from(self, log):
        """The second of the run from which the picture is judged as play."""
        if self.level is None or log is None or len(log.plays_from) <= self.level:
            return self.play_from
        return log.plays_from[self.level]

    def combat_at(self, log):
        """The second of the run from which there is a fight on screen, or None."""
        if self.combat_after is None or log is None or len(log.plays_from) <= self.level:
            return self.combat_from
        return log.plays_from[self.level] + self.combat_after

    def live_script(self):
        """The line the walk of a level is, with times counted from the moment the level is in play."""
        fire = None if self.combat_after is None else self.level_walk_from + self.combat_after
        walking = walk(self.level_walk_from, self.seconds, fire)
        return f"{self.level_skips},{walking}" if self.level_skips else walking

    def over_at(self, log):
        """The second of the run from which nothing is judged, or None."""
        if self.over_after is None or log is None or log.in_play_at is None:
            return None
        return log.in_play_at + self.over_after

    def input_script(self):
        # A scenario whose menus are steps has no walk by the clock: its walk is a step's (or the level's).
        if self.level is not None or self.steps:
            return self.inputs
        steps = walk(self.play_from, self.seconds - 2, self.combat_from, self.rest)
        return f"{self.inputs},{steps}" if self.inputs else steps

    def step_script(self):
        """The pad entries the steps send (a console line, `!...`, is not one), as one script."""
        return ",".join(entry for step in self.steps for entry in step.send.split(",")
                        if entry and not entry.startswith("!"))

    def switches(self, dump_folder=None, dump_every=0):
        values = {
            "MW2_REPORT": "1", "MW2_REPORT_SECONDS": "1", "MW2_STUTTERS": "1",
            "MW2_RUN_SECONDS": str(self.seconds), "MW2_CONSOLE": self.console,
            "MW2_INPUT_SCRIPT": self.input_script(),
        }
        if dump_folder and dump_every:
            values["MW2_DUMP_FRAMES"] = dump_folder
            values["MW2_DUMP_FRAME_EVERY"] = str(dump_every)
            values["MW2_DUMP_FRAMES_AFTER_SECONDS"] = str(int(self.play_from))
        values.update(self.options)
        return values


# Start five times over the first twenty seconds: the title screen, and the
# screens a first run puts before the menu. Then A as the level opens: a
# fresh install has no save device and the title asks before it goes on.
_TO_LEVEL = "8:start,11:start,14:start,17:start,20:start,50:a,55:a,60:a"
# The multiplayer's title screen: the only press of a match by the clock (its menus are steps).
_TITLE_START = "18:start"
_LOCAL_MATCH = "30:set onlinegame 0;30.5:set systemlink 1;33:map "
# A match is empty for its first forty seconds of play and has six bots after.
_MATCH_PLAY = 70
_MATCH_FIGHT = 110


def _match_menus(team, klass, fire, bots=False, dialog=(), first_timeout=150):
    """The team menu, the class menu and the walk after them of a match, made as the screen shows each one.

    `team` and `klass` are the words a menu's screen is known by (any one of them shows the menu: the recognition
    loses some; `team` empty for a title that has no team menu), `dialog` the words of a dialog the menu opens (a
    cursor on a wrong entry, or the screen a wrong entry goes back to). A menu is pressed only while the screen shows
    it; its press counts when the screen then shows the next menu, or none of the menus' and the dialog's words, on
    three agreeing reads (`wait_stable`); a menu that is still there after `repeat` presses fails the run by name.
    The walk is written once the match is on screen, `fire` s into it (None: the player never fires); `bots` adds the
    six bots 36 s after it began (a match that is empty for its first part); a title whose bots are in the match from
    its start has none."""
    klass_any = "|".join(klass)
    klass_gone = "&".join("!" + words for words in (*klass, *dialog))
    steps = ()
    class_wait, class_timeout = klass_any, first_timeout
    if team:
        team_any = "|".join(team)
        team_gone = "&".join("!" + words for words in (*team, *dialog))
        steps = (Step("team select", "0:a", wait=team_any, timeout=first_timeout, settle=0, only_if=team_any, repeat=2,
                      passed=f"{klass_any}|{team_gone}", passed_timeout=30, fail="never left team select"),)
        class_wait, class_timeout = f"{klass_any}|{team_gone}", 30
    steps += (
        Step("class select", "0:a", wait=class_wait, timeout=class_timeout, settle=0, only_if=klass_any, repeat=2,
             passed=klass_gone, passed_timeout=30, fail="never left class select"),
        Step("in the match", walk(1.0, 200.0, fire), settle=36 if bots else 0, begins_play=True),
    )
    return steps + (Step("six bots", "!bots 6", settle=1),) if bots else steps


# Modern Warfare 3's match menus, as the screen shows them: CHOOSE TEAM (the first entry, Spetsnaz, is the one
# an A takes), then CHOOSE CLASS (the first class), then the match. Nothing is sent before the match is on screen:
# the left stick moves a menu's cursor (up from the first entry wraps to END GAME, whose A opens a YES / NO dialog).
# A press that falls in the first-visit hold (15 s on a Mali, the title frozen) is kept by the title and made when
# it ends, so a step is pressed, waited on for `passed_timeout` s (longer than the hold), and pressed again only if
# its menu is still there, twice at most. A menu that is not left is a FAIL that names it ("never left team
# select"), not a scene of another kind. The six bots come 36 s after the walk begins, as the fixed script had them
# 36 s after its play began; the walk is written once the match is on screen. (The screen texts are the ones
# the phone showed in the K56 runs of 3 December 2026; the first run of this script on a phone is to confirm
# that the recognition reads them: a wrong phrase fails as `team select` / `never left team select`.)
_MW3_MATCH_STEPS = _match_menus(("choose team",), ("choose class",), fire=40.0, bots=True, dialog=("yes no",))

# Black Ops III's first screens, on any profile: the title waits for A, a profile with no settings asks for its
# brightness and safe area, then the main menu (ZOMBIES highlighted, MULTIPLAYER, STORE, PLAY LOCAL).
_BO3_START = (
    Step("title screen", "0:a", wait="to start", timeout=150, settle=3),
    Step("first-run screens", wait="brightness|safe area|play local", timeout=60, settle=0),
    Step("brightness and safe area", "0:a", only_if="brightness|safe area", repeat=4, settle=3),
)
# A zombies map: ZOMBIES, Join Public Game (it opens the maps), the map (Shadows of Evil is the first, The Giant the
# second: `down`), A starts it.
_BO3_ZOMBIES = (
    Step("main menu", "0:a", wait="play local", timeout=60, settle=2),
    Step("Zombies", "0:a", wait="join public game", timeout=30, settle=2),
)

SUITE = [
    Scenario("mw2-campaign", "mw2", "CAMPAIGN", 150, "24:set ui_autoContinue 1;25:devmap trainer;65:god", _TO_LEVEL, 65,
             "Modern Warfare 2, S.S.D.D.: the camp in sunlight"),
    # The title screen is by the clock; the team menu (CHOOSE TEAM, OPFOR / TF 141, AUTO ASSIGN, END GAME) and the
    # class menu (CHOOSE CLASS, GRENADIER ... RIOT CONTROL) are steps (Flip 2 reads of 3 December 2026), and the
    # bots join 36 s after the walk, as `_MW3_MATCH_STEPS` has them.
    Scenario("mw2-bots", "mw2", "MULTIPLAYER", 170, "16:map mp_rust", _TITLE_START, _MATCH_PLAY,
             "Modern Warfare 2, Rust: empty, then six bots", combat_from=_MATCH_FIGHT,
             steps=_match_menus(("choose team", "auto assign"), ("choose class", "riot control"), fire=40.0, bots=True,
                                dialog=("yes no",))),
    Scenario("mw3-campaign", "mw3", "CAMPAIGN", 170, "24:set ui_autoContinue 1;25:devmap sp_ny_manhattan;65:god", _TO_LEVEL,
             95, "Modern Warfare 3, Black Tuesday: the street fight", combat_from=95),
    # Modern Warfare 3's `map` opens a lobby and stops there: its match is started through the menus
    # (A on the title screen, the second entry, A on Start Game with the map chosen by its dvar: by the clock,
    # they come before the level loads). From the match's team menu on, the screen decides (_MW3_MATCH_STEPS):
    # the level's first visit holds the title for 15 s on a Mali, so a press by the clock fell in the hold and
    # the stick of the walk then moved the menu's cursor (Mali-G57 runs of 3 December 2026: the cursor landed on
    # END GAME, and the run was judged as a scene of another kind).
    Scenario("mw3-bots", "mw3", "MULTIPLAYER", 170, "46:set ui_mapname mp_dome",
             "30:a,36:down,37:a,48:a", _MATCH_PLAY,
             "Modern Warfare 3, Dome: empty, then six bots", combat_from=_MATCH_FIGHT,
             steps=_MW3_MATCH_STEPS),
    # The first wave kills a player who only walks 38 to 57 seconds after play begins (`god` and
    # `notarget` do nothing in Special Ops, with `devmap` either), and the results screen then
    # stands still, which is not a frozen picture: the mission is judged for its first 35 seconds.
    Scenario("mw3-survival", "mw3", "CAMPAIGN", 100, "24:set specialops 1;25:map so_survival_mp_dome",
             _TO_LEVEL, 55, "Modern Warfare 3, Survival on Dome: the first wave", combat_from=55, over_after=35),
    Scenario("cod4-campaign", "cod4", "CAMPAIGN", 150, "25:devmap bog_b;65:god", _TO_LEVEL, 65,
             "Call of Duty 4, The Bog: the first visit that stalled", combat_from=65),
    Scenario("cod4-bots", "cod4", "MULTIPLAYER", 170, _LOCAL_MATCH + "mp_crash", _TITLE_START, _MATCH_PLAY,
             "Call of Duty 4, Crash: empty, then six bots", combat_from=_MATCH_FIGHT,
             steps=_match_menus(("choose team", "auto assign", "opfor marines"), ("choose class", "pointman marksman"),
                                fire=40.0, bots=True, dialog=("yes no",))),
    Scenario("aw-campaign", "aw", "CAMPAIGN", 210, "24:set ui_autoContinue 1;25:devmap seoul;65:god", _TO_LEVEL, 65,
             "Advanced Warfare, Induction (Seoul): the drop and the street", combat_from=65),
    # The menus up to Start Game are by the clock (they come before the match loads); the team menu (CHANGE TEAM,
    # AUTO ASSIGN, SENTINEL / ATLAS, SPECTATOR) and the loadout menu (CHANGE LOADOUT, CUSTOM 2 ... CUSTOM 10,
    # WILDCARD) are steps (Flip 2 reads of 3 December 2026: the team menu stood 38 s on screen and the clock's
    # A at 100 s was the first press into it). Nothing is sent before the match is on screen.
    Scenario("aw-match", "aw", "MULTIPLAYER", 200, "45:set ui_mapname mp_prison",
             "20:down:0.07,22:down:0.07,24:a,38:down:0.07,40:a,54:a", 125,
             "Advanced Warfare, Riot in a private match, empty",
             steps=_match_menus(("change team", "spectator", "sentinel atlas"), ("change loadout", "wildcard"), fire=None,
                                dialog=("start game",))),
    # The sun's shadows are off where a phone would not hold its rate with them (MW2_SHADOWS); here
    # they are on, on the map a tester saw them flicker on, and the player stands half the time.
    Scenario("aw-shadows", "aw", "MULTIPLAYER", 230, "45:set ui_mapname mp_solar",
             "20:down:0.07,22:down:0.07,24:a,38:down:0.07,40:a,54:a,100:a,106:a,112:a", 125,
             "Advanced Warfare, Solar in a private match, empty, the sun's shadows on", options={"MW2_SHADOWS": "1"},
             rest=12.0),
    # Semper Fi opens with two and a half minutes the player is tied up for (the briefing, the camp,
    # the rescue): the walk and the fight begin where the pad is given back.
    Scenario("waw-campaign", "waw", "CAMPAIGN", 240, "34:devmap mak;176:god",
             "8:start,12:a,16:start,20:start,24:start", 178,
             "World at War, Semper Fi: the village after the rescue", combat_from=178),
    Scenario("waw-zombies", "waw", "CAMPAIGN", 180, "34:devmap nazi_zombie_prototype;80:god",
             "8:start,12:a,16:start,20:start,24:start", 86,
             "World at War, Nazi Zombies, Nacht der Untoten: the first rounds", combat_from=86),
    # The title screen is by the clock; the team menu (CHANGE TEAM, WEHRMACHT / RED ARMY, AUTO ASSIGN, END GAME) and
    # the class menu (CHOOSE CLASS, DEMOLITIONIST ... MARKSMAN) are steps (Flip 2 reads of 3 December 2026).
    Scenario("waw-bots", "waw", "MULTIPLAYER", 170, _LOCAL_MATCH + "mp_dome", _TITLE_START, _MATCH_PLAY,
             "World at War, Dome: empty, then six bots", combat_from=_MATCH_FIGHT,
             steps=_match_menus(("change team", "wehrmacht red army", "auto assign"),
                                ("choose class", "demolitionist infiltrator"), fire=40.0, bots=True, dialog=("yes no",))),
    # Black Ops. The Start presses skip the game's opening movie, a minute long with sound, as a player
    # would: the times after them are counted from a start without it. Operation 40 opens on its
    # briefing and the bar, and the fight in the street follows: the A presses are the first run's
    # screens and the notice that saves overwrite.
    Scenario("bo1-campaign", "bo1", "CAMPAIGN", 190, "30:devmap cuba;100:god",
             "8:start,11:start,14:start,22:a,26:a,75:a,80:a", 110,
             "Black Ops, Operation 40: the bar and the street", combat_from=110),
    # Zombies start by the launcher's level, as the app's Zombies entry starts them; the title loads
    # the map by itself about twenty seconds in.
    Scenario("bo1-zombies", "bo1", "CAMPAIGN", 160, "68:god", "8:start,11:start,14:start", 72,
             "Black Ops, Kino der Toten: the lobby and the first rounds", combat_from=72,
             options={"MW2_CONTENT_LEVEL": "zombie_theater"}),
    # The title's own bots (Combat Training's) are in the match from its start: there is no calm part.
    # The multiplayer loads the match at once, with no movie before it, and opens on CHOOSE CLASS (CUSTOM 1 ...
    # CUSTOM 5, SELECT EQUIPMENT) with no team menu: it stood 50 s on screen on the Flip 2 (3 December 2026) before
    # the clock's first A. The class menu is the one step; nothing is sent before the match is on screen.
    Scenario("bo1-bots", "bo1", "MULTIPLAYER", 200, "", "", 125,
             "Black Ops, Nuketown: Team Deathmatch with six of the title's bots", combat_from=125,
             options={"MW2_BOTS": "6"},
             steps=_match_menus((), ("choose class", "custom 1 custom 2", "select equipment"), fire=0.0)),
    # Call of Duty: Ghosts, as a player starts each part on a first run: Start on the title screen, then A
    # on Campaign, New Game, the save notice and Regular. Ghost Stories opens on its loading movie and
    # its story, and the player walks the hill with his brother and father from where the pad is given back.
    Scenario("ghosts-campaign", "ghosts", "CAMPAIGN", 300, "", "20:start,24:a,27:a,30:a,33:a", 180,
             "Ghosts, Ghost Stories: the hill after the story"),
    # The multiplayer opens on its menu: Local Play (the second entry), Join Game, Continue, Start Match
    # (the lobby's Friendly and Enemy Bots are 3 each, from MW2_BOTS as from the app's Bots entry), by the clock;
    # then the team menu (CHANGE TEAM, AUTO ASSIGN, GHOSTS / FEDERATION, SPECTATOR: A takes Auto-Assign) and the
    # class menu (CHANGE LOADOUT, LOADOUT 1 ... 6, STRIKE PACKAGE) are steps while the match loads. The bots are in
    # the match from its start, so the player fires from its first seconds.
    Scenario("ghosts-bots", "ghosts", "MULTIPLAYER", 220, "",
             "20:down,22:a,26:a,30:a,34:a", 110,
             "Ghosts, Prison Break: Team Deathmatch with six of the title's bots", combat_from=110,
             options={"MW2_BOTS": "6"},
             steps=_match_menus(("change team", "auto assign", "ghosts federation"), ("change loadout", "strike package"),
                                fire=0.0, dialog=("start the match",))),
    # Extinction is the multiplayer in another mode, named in the launch data the app's Extinction entry
    # gives (MainActivity.pickMode): the same menu and Local Play, Start Match on Point of Contact.
    Scenario("ghosts-extinction", "ghosts", "MULTIPLAYER", 220, "",
             "20:down,22:a,26:a,30:a,34:a,64:a,68:a,72:a,76:a,80:a,84:a,88:a,92:a", 110,
             "Ghosts, Extinction, Point of Contact: the town before the first drill", combat_from=110,
             options={"MW2_LAUNCH_DATA": "".join("%02x" % {3: 10, 905: 4, 981: 1}.get(at, 0) for at in range(1000))}),
    # Black Ops III is an app that is set up already (`--suffix` names it: its game code is built on the phone
    # from the disc and the map packs in minutes), run as it is. The zombies title is the app's MULTIPLAYER
    # entry and the multiplayer its CAMPAIGN. The menus are A through the lobby; a zombies map comes into play
    # at 53 s (what the phone has compiled) to 105 s (a fresh install) and a player who only walks goes down
    # about 40 s after the spawn, which ends the game (docs/visualqa.md), so the walk starts when the log says
    # the level is in play and the picture is judged from there to the player going down.
    Scenario("bo3-soe", "bo3", "MULTIPLAYER", 190, "", "", 48,
             "Black Ops III, Shadows of Evil: the street to the player going down", prepared=True, level=1,
             combat_after=20, rain=True,
             steps=_BO3_START + _BO3_ZOMBIES + (
                 Step("Shadows of Evil", "0:a", wait="streets of morg", timeout=30, settle=1, starts_level=True),
                 Step("skip the opening film", "0:a,3:a", wait="to skip", timeout=240, settle=1),
             )),
    # The Giant is a map pack's; its opening film is skipped by A.
    Scenario("bo3-giant", "bo3", "MULTIPLAYER", 190, "", "", 48,
             "Black Ops III, The Giant: the mainframe to the player going down", prepared=True, level=1,
             combat_after=20, needs_pack="The Giant", view_jumps=True, level_skips="",
             steps=_BO3_START + _BO3_ZOMBIES + (
                 Step("The Giant", "0:down", wait="mission briefing", timeout=30, settle=1.5),
                 Step("start The Giant", "0:a", wait="secret facility", timeout=15, settle=1, starts_level=True),
                 # The opening film plays before the level is in play (the log's `in play at` comes with it, or
                 # after it where the load is slow): A skips it.
                 Step("skip the opening film", "0:a,3:a", wait="to skip", timeout=240, settle=1),
             )),
    # Black Ops III's multiplayer is online ("Public Match"); a match with bots is the local one: Play Local,
    # Multiplayer, Setup Game, Setup Bots (three a side, with the right arrow), Start Game, on Combine's Team
    # Deathmatch, which is its default. Each step waits for the screen of the one before (a Flip 2 takes seconds
    # longer than a Thor to load the lobby, and a profile that has not chosen a specialist meets Choose
    # Specialist there: a tutorial that waits for RB, the left stick to the right, then A, A; and one that has no
    # settings yet asks for the brightness and the safe area first). After Start Game the map loads (the log's
    # first world frames come 40 to 70 s later), then the team intro (map flyover, COP / BLACK OPS, the loading tip)
    # stands still for 5.1 to 5.3 s (the standstill: Thor, five runs, e9d85c06 and 5bf2df8c; every thread waiting
    # was read in one run only), and then Choose Class comes: play is judged from the A that takes the first class, as `begins_play` says, not from the first
    # world frame after the load. The bots are in the match from its start.
    # The menus take a Thor 80 s and a Flip 2 170 s, and the match loads 60 to 80 s more, hence the length.
    Scenario("bo3-bots", "bo3", "CAMPAIGN", 260, "", "", 100,
             "Black Ops III, Combine: Team Deathmatch, local, with three bots a side", prepared=True,
             level=2, level_skips="", level_walk_from=8.0, combat_after=0,
             steps=_BO3_START + (
                 Step("main menu", "0.2:down,0.9:down,1.6:down", wait="play local", timeout=60, settle=2.5),
                 Step("Play Local", "0:a", settle=1.5),
                 Step("Play Local dialog", "0:a", wait="local area network", timeout=20),
                 Step("local menu", "0:a", wait="find lan game", timeout=30),
                 Step("multiplayer lobby", wait="setup game|choose specialist", timeout=180, settle=2),
                 Step("browse specialists", "0:rb", only_if="choose specialist", settle=2),
                 Step("pick an ability", "0:lx+:0.4", after="browse specialists", settle=2),
                 Step("unlock", "0:a", after="browse specialists", settle=2),
                 Step("unlock confirmation", "0:a", wait="unlock confirmation", timeout=15, after="browse specialists"),
                 Step("lobby after the specialist", wait="setup game", timeout=60, after="browse specialists", settle=2),
                 Step("Setup Game", "0:down", settle=1),
                 Step("open Setup Game", "0:a", settle=1),
                 Step("Setup Game menu", "0.2:down,0.9:down,1.6:down", wait="change game mode", timeout=20, settle=2.5),
                 Step("open Setup Bots", "0:a", settle=1),
                 Step("Setup Bots", "0.2:right,0.9:right,1.6:right,2.3:down,3.0:right,3.7:right,4.4:right",
                      wait="desired team size", timeout=20, settle=5.5),
                 Step("leave Setup Bots", "0:b", wait="desired team size", timeout=10, settle=2),
                 Step("close the Setup Game menu", "0:b", wait="change game mode", timeout=20, settle=2),
                 Step("up to Start Game", "0:up", wait="!change game mode", timeout=20, settle=1.5),
                 Step("Start Game", "0:a", settle=1, starts_level=True),
                 Step("team intro and loading", wait="choose class", timeout=240, settle=0.5),
                 Step("Choose Class", "0:a,3:a", settle=4, begins_play=True),
             )),
]


def named(name):
    for scenario in SUITE:
        if scenario.name == name:
            return scenario
    raise SystemExit(f"no scenario {name}: one of {', '.join(scenario.name for scenario in SUITE)}")
