"""tools/visualqa's checks on pictures drawn here: no frame of a game is needed or kept."""
from pathlib import Path
import sys
import tempfile
import unittest

import cv2
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/visualqa"))

import detectors  # noqa: E402
import device  # noqa: E402
import frames  # noqa: E402
import gamelog  # noqa: E402
import scenarios  # noqa: E402
import screen  # noqa: E402
import visualqa  # noqa: E402

WIDTH, HEIGHT = 960, 540


def scene(seed=1):
    """A textured picture: blurred noise over a slope of brightness, as a wall and a floor are."""
    noise = np.random.default_rng(seed).integers(70, 190, (HEIGHT // 12, WIDTH // 12, 3)).astype(np.uint8)
    return cv2.GaussianBlur(cv2.resize(noise, (WIDTH, HEIGHT), interpolation=cv2.INTER_CUBIC), (0, 0), 8)


def run_of(pictures, rate=60.0):
    return frames.measure(frames.Frame(index, index / rate, picture) for index, picture in enumerate(pictures))


def checks(pictures, rate=60.0, **context):
    found = detectors.from_pictures(run_of(pictures, rate), detectors.Context(**context), detectors.Thresholds())
    return {finding.check: finding.severity for finding in found}


def drifting(count, base=None):
    """Frames of one scene sliding sideways two pixels a frame: a view that moves and has no fault."""
    base = scene() if base is None else base
    return [np.roll(base, 2 * index, axis=1) for index in range(count)]


class PictureChecks(unittest.TestCase):
    def test_clean_run_passes(self):
        self.assertEqual(checks(drifting(40)), {})

    def test_whole_frame_flash(self):
        pictures = drifting(40)
        pictures[20] = cv2.add(pictures[20], 13)
        self.assertEqual(checks(pictures).get("flicker"), detectors.FAIL)
        # In a menu too: the fault it was measured on was seen in a lobby.
        self.assertEqual(checks(pictures, assume_play=False).get("flicker"), detectors.FAIL)

    def test_flash_nobody_sees_is_not_flicker(self):
        pictures = drifting(40)
        pictures[20] = cv2.add(pictures[20], 1)
        self.assertEqual(checks(pictures), {})

    def test_a_step_that_stays_is_not_flicker(self):
        pictures = drifting(40)
        for index in range(20, 40):
            pictures[index] = cv2.add(pictures[index], 13)
        self.assertNotIn("flicker", checks(pictures))

    def test_flash_at_thirty_frames_a_second(self):
        # Each of the game's frames recorded twice: the flash is two frames of the recording long.
        game = drifting(20)
        game[10] = cv2.add(game[10], 13)
        pictures = [picture for picture in game for _ in range(2)]
        self.assertEqual(checks(pictures).get("flicker"), detectors.FAIL)

    def wedge(self, picture):
        lit = picture.copy()
        cv2.fillPoly(lit, [np.array([[100, 500], [900, 150], [900, 420]])], (235, 240, 250))
        return lit

    def bar(self, picture, left=300, wide=14):
        lit = picture.copy()
        lit[60:420, left:left + wide] = (235, 240, 250)
        return lit

    def test_rain_bar_is_said_where_it_rains_and_failed_elsewhere(self):
        # A drop close to the camera, the view standing: a bright bar 1.5% of the picture wide, two thirds of it high.
        still = [scene()] * 60
        still[20] = self.bar(still[20])
        self.assertEqual(checks(still).get("local-flicker"), detectors.FAIL)
        self.assertEqual(checks(still, rain=True).get("local-flicker"), detectors.NOTE)
        # A broad patch is not a drop, nor a squat one, nor one that went dark for a frame.
        broad = [scene()] * 60
        broad[20] = self.bar(broad[20], wide=90)
        self.assertEqual(checks(broad, rain=True).get("local-flicker"), detectors.FAIL)
        squat = [scene()] * 60
        squat[20] = squat[20].copy()
        squat[20][150:300, 300:340] = (235, 240, 250)
        self.assertEqual(checks(squat, rain=True).get("local-flicker"), detectors.FAIL)
        dark = [scene()] * 60
        dark[20] = dark[20].copy()
        dark[20][60:420, 300:314] = 0
        self.assertEqual(checks(dark, rain=True).get("local-flicker"), detectors.FAIL)

    def test_a_frame_of_another_view_is_said_where_the_map_has_them(self):
        # The whole view shifted for one frame, further than a jolt of a hit moves it (The Giant, on the PC build too).
        blocks = np.random.default_rng(3).integers(0, 255, (54, 96, 3)).astype(np.uint8)
        base = cv2.resize(blocks, (WIDTH, HEIGHT), interpolation=cv2.INTER_NEAREST)
        still = [base] * 60
        still[20] = np.roll(base, 230, axis=1)
        self.assertEqual(checks(still).get("local-flicker"), detectors.FAIL)
        self.assertEqual(checks(still, view_jumps=True).get("local-flicker"), detectors.NOTE)

    def test_patch_lit_for_one_frame(self):
        pictures = drifting(60)
        pictures[20] = self.wedge(pictures[20])
        # One frame of it in a run is the fault: the faults found were single frames.
        self.assertEqual(checks(pictures).get("local-flicker"), detectors.FAIL)
        # A menu's own animation may flash; the patches are judged in play alone.
        self.assertNotIn("local-flicker", checks(pictures, assume_play=False))

    def test_in_a_fight_flashes_are_remarked_not_failed(self):
        pictures = drifting(60)
        pictures[20] = self.wedge(pictures[20])
        pictures[40] = self.wedge(pictures[40])
        self.assertEqual(checks(pictures, combat_from=0.0).get("local-flicker"), detectors.NOTE)
        # A patch that lights a third of the frame moves its mean, and is still not the whole frame's flicker.
        self.assertNotIn("flicker", checks(pictures))

    def test_jolt_of_a_hit_is_not_flicker(self):
        # One frame of the same picture moved and back, as a hit moves the player's view.
        base = scene()
        pictures = [base] * 20 + [np.roll(base, 24, axis=1)] + [base] * 20 + [np.roll(base, -20, axis=0)] + [base] * 20
        pictures = [cv2.add(picture, index % 2) for index, picture in enumerate(pictures)]
        self.assertNotIn("local-flicker", checks(pictures))

    def test_fast_turn_is_not_flicker(self):
        base = scene()
        pictures = [np.roll(base, 37 * index, axis=1) for index in range(40)]
        self.assertEqual(checks(pictures), {})

    def test_post_passing_in_a_turn_is_not_flicker(self):
        # A dark post 60 pixels thick crossing the view 100 pixels a frame: where it stands in a
        # frame neither neighbour has it, and each neighbour has it a little further on.
        pictures = []
        for index in range(12):
            picture = scene().copy()
            picture[60:480, 150 + 100 * (index % 6):210 + 100 * (index % 6)] = 20
            pictures.append(cv2.add(picture, index % 2))
        self.assertNotIn("local-flicker", checks(pictures))
        # The same patch in one frame alone is in neither neighbour anywhere.
        still = drifting(12)
        still[6] = still[6].copy()
        still[6][60:480, 450:510] = 20
        self.assertEqual(checks(still).get("local-flicker"), detectors.FAIL)

    def test_post_passed_close_while_strafing_is_not_flicker(self):
        # A post so near that it crosses the picture between two frames: a narrow band from the
        # top down most of the picture in one frame alone, while the view moves.
        base = scene()
        moving = [np.roll(base, 14 * index, axis=1) for index in range(12)]
        post = [picture.copy() for picture in moving]
        post[6][0:470, 600:700] = 25
        self.assertNotIn("local-flicker", checks(post))
        # Standing still, the same band is a flash.
        still = drifting(12)
        still[6] = still[6].copy()
        still[6][0:470, 600:700] = 25
        self.assertEqual(checks(still).get("local-flicker"), detectors.FAIL)
        # And so is a wide patch from the top while the view moves.
        wide = [picture.copy() for picture in moving]
        wide[6][0:470, 200:700] = 25
        self.assertEqual(checks(wide).get("local-flicker"), detectors.FAIL)

    def lattice(self, picture):
        holed = picture.copy()
        for row in range(8):
            for column in range(12):
                left = 60 + column * 45
                top = 30 + row * 30 + (15 if column % 2 else 0)
                holed[top:top + 17, left:left + 17] = 0
        return holed

    def test_block_lattice(self):
        pictures = drifting(30)
        for index in range(10, 16):
            pictures[index] = self.lattice(pictures[index])
        found = checks(pictures)
        self.assertEqual(found.get("blocks"), detectors.FAIL)

    def test_a_lattice_that_moves_with_the_picture_is_said_where_the_map_has_a_wall(self):
        # A wall of blocks a block's size passing in a turn: the lattice slides with the picture, 6 pixels a frame.
        wall = self.lattice(scene())
        moving = [np.roll(wall, 6 * index, axis=1) for index in range(30)]
        self.assertEqual(checks(moving).get("blocks"), detectors.FAIL)
        self.assertEqual(checks(moving, block_wall=True).get("blocks"), detectors.NOTE)
        # A game at 30 frames a second, recorded twice a frame: the repeated frames say nothing either way.
        self.assertEqual(checks([picture for picture in moving for _ in range(2)], block_wall=True).get("blocks"),
                         detectors.NOTE)

    def test_a_lattice_that_stands_on_the_frame_fails_where_the_map_has_a_wall(self):
        # The renderer's blocks keep their place while the view moves (the test above's lattice, frames 10 to 15)...
        pictures = drifting(30)
        for index in range(10, 16):
            pictures[index] = self.lattice(pictures[index])
        self.assertEqual(checks(pictures, block_wall=True).get("blocks"), detectors.FAIL)
        # ...blocks of one grid that come and go from frame to frame, a third of them each time, are new in theirs...
        rng = np.random.default_rng(7)
        pictures = drifting(30)
        for index in range(10, 16):
            holed = pictures[index].copy()
            for row in range(9):
                for column in range(14):
                    if rng.random() < 0.67:
                        holed[60 + row * 34:77 + row * 34, 170 + column * 34:187 + column * 34] = 0
            pictures[index] = holed
        self.assertEqual(checks(pictures, block_wall=True).get("blocks"), detectors.FAIL)
        # ...a chequer of blocks that swaps its squares every frame on a ground that shows nothing else (Modern
        # Warfare 3's Dome's came back a block along over its sky) has nothing round it that moved with it...
        ground = np.full((HEIGHT, WIDTH, 3), 128, np.uint8)
        pictures = [ground] * 30
        for index in range(10, 16):
            chequer = ground.copy()
            for row in range(8):
                for column in range(20):
                    if (row + column + index) % 2 == 0:
                        chequer[100 + row * 16:114 + row * 16, 200 + column * 16:214 + column * 16] = 0
            pictures[index] = chequer
        self.assertEqual(checks(pictures, block_wall=True).get("blocks"), detectors.FAIL)
        # ...and a lattice found a whole block along, with its picture, reads as the renderer's grid.
        wall = self.lattice(scene())
        self.assertEqual(checks([np.roll(wall, 16 * index, axis=1) for index in range(30)], block_wall=True).get(
            "blocks"), detectors.FAIL)

    def test_how_far_a_lattice_moved(self):
        keep = np.ones((HEIGHT, WIDTH), bool)
        wall = frames.block_picture(self.lattice(scene()))

        def moved(before, now):
            return frames.lattice_moved(before, now, frames.block_lattice(now, keep)[3], keep)

        self.assertEqual(moved(wall, wall), 0.0)
        # 5 pixels of the picture the block check reads, 960 wide, are 10 of one 1920 wide.
        self.assertEqual(moved(wall, np.roll(wall, 5, axis=1)), 10.0)
        # Blocks that were not in the frame before, or with another picture round them, are not found there.
        self.assertTrue(np.isnan(moved(frames.block_picture(scene()), wall)))
        self.assertTrue(np.isnan(moved(frames.block_picture(self.lattice(scene(seed=4))), wall)))
        self.assertTrue(np.isnan(moved(None, wall)))

    def test_round_holes_are_not_a_block_lattice(self):
        # Solar's honeycomb wall through the encoder: holes of a block's size in rows and columns
        # with their corners gone, 0.85 of the box round each.
        pictures = drifting(30)
        corners = np.array([(5, 0), (12, 0), (17, 5), (17, 12), (12, 17), (5, 17), (0, 12), (0, 5)])
        for index in range(10, 16):
            for row in range(8):
                for column in range(12):
                    place = (60 + column * 45, 30 + row * 30 + (15 if column % 2 else 0))
                    cv2.fillPoly(pictures[index], [corners + place], (0, 0, 0))
        self.assertNotIn("blocks", checks(pictures))

    def test_small_square_holes_are_not_a_block_lattice(self):
        # A perforated screen on Riot: square holes in rows and columns, half a block's side.
        pictures = drifting(30)
        for index in range(10, 16):
            for row in range(10):
                for column in range(14):
                    left, top = 300 + column * 12, 100 + row * 12
                    pictures[index][top:top + 8, left:left + 8] = 0
        self.assertNotIn("blocks", checks(pictures))

    def test_scattered_rectangles_are_not_a_lattice(self):
        picture = scene()
        spots = np.random.default_rng(5).integers(0, 400, (12, 2))
        for across, down in spots:
            side = 10 + (across % 14)
            picture[down:down + side, across * 2:across * 2 + side] = 0
        self.assertNotIn("blocks", checks([picture] * 8 + drifting(8, picture)))

    def test_black_in_play(self):
        pictures = drifting(30) + [np.zeros((HEIGHT, WIDTH, 3), np.uint8)] * 360 + drifting(30)
        self.assertEqual(checks(pictures).get("black"), detectors.FAIL)
        self.assertNotIn("black", checks(pictures, assume_play=False))

    def test_short_fade_is_not_a_fault(self):
        pictures = drifting(30) + [np.zeros((HEIGHT, WIDTH, 3), np.uint8)] * 60 + drifting(30)
        self.assertNotIn("black", checks(pictures))

    def test_dark_wall_is_not_black(self):
        # A wall of an unlit doorway seen up close: levels 4 to 13 all over, varying by 1.2 among its
        # pixels (Black Tuesday's walls: 1.9 to 3.0).
        noise = np.random.default_rng(3).integers(3, 15, (HEIGHT // 4, WIDTH // 4, 3)).astype(np.uint8)
        wall = cv2.GaussianBlur(cv2.resize(noise, (WIDTH, HEIGHT), interpolation=cv2.INTER_CUBIC), (0, 0), 2)
        pictures = drifting(30) + drifting(360, wall) + drifting(30)
        self.assertNotIn("black", checks(pictures))
        self.assertNotIn("uniform", checks(pictures))

    def test_washed_white(self):
        washed = cv2.add(cv2.convertScaleAbs(scene(), alpha=0.2), 200)
        self.assertEqual(checks(drifting(30) + [washed] * 360).get("white"), detectors.FAIL)

    def test_ground_gone(self):
        pictures = drifting(60)
        for index in (20, 21, 40, 41):
            pictures[index] = pictures[index].copy()
            pictures[index][300:540, 200:760] = (128, 128, 128)
        self.assertEqual(checks(pictures).get("missing"), detectors.FAIL)

    def test_post_filling_a_column_is_not_ground_gone(self):
        # A post of one colour strafed past close by: the frame before, its edge was inside a
        # column of regions (60 pixels wide here); now it fills that column, the rest standing.
        def strafed(paint):
            pictures = drifting(60)
            for index in (19, 20, 39, 40):
                pictures[index] = pictures[index].copy()
                left = 510 if index in (19, 39) else 478
                paint(pictures[index], left)
            return pictures

        def post(picture, left):
            picture[0:360, left:left + 64] = (40, 50, 60)

        self.assertNotIn("missing", checks(strafed(post)))

        # Flat region by region but a different colour in each, it is not one surface, and fails.
        def patched(picture, left):
            for row in range(6):
                picture[60 * row:60 * row + 60, left:left + 64] = 20 + 30 * (row % 2)

        self.assertEqual(checks(strafed(patched)).get("missing"), detectors.FAIL)

    def test_frozen_while_the_game_runs(self):
        still = scene()
        pictures = drifting(60) + [still] * 240 + drifting(60)
        log = gamelog.parse("".join(
            f"[i] report: second {second}: 60 frames, 60 on time, the longest 17 ms; a frame\n" for second in range(0, 8))
            + "[i] report: 400 frames in 7 s, 400 of them of the world\n")
        self.assertEqual(checks(pictures, log=log).get("frozen"), detectors.FAIL)
        # Without a log nothing says the game went on: a still view is not a fault.
        self.assertNotIn("frozen", checks(pictures))


BLACK = np.zeros((HEIGHT, WIDTH, 3), np.uint8)


def play_log(seconds, began=2.0, more=""):
    """A run's log: in play from `began`, and 60 frames made in each of its first `seconds` seconds."""
    return gamelog.parse(
        f"[i] stutters: in play at {began:.3f} s, watching\n"
        + "".join(f"[i] report: second {second}: 60 frames, 60 on time, the longest 17 ms; a frame\n"
                  for second in range(seconds))
        + more + f"[i] report: {60 * seconds} frames in {seconds} s, {60 * seconds} of them of the world\n")


class OpeningFade(unittest.TestCase):
    """A level that opens on black and fades in (Shadows of Evil: 5.4 s from 1 s before the log's "in play at")."""

    def test_opening_on_black_is_said_not_failed(self):
        # Ten pictures a second: the loading screen's last second, six seconds of black from one second
        # before the log says the level is in play, then the level.
        pictures = drifting(10) + [BLACK] * 60 + drifting(20)
        found = checks(pictures, rate=10.0, log=play_log(12))
        self.assertEqual(found.get("black"), detectors.NOTE)
        self.assertEqual(found.get("frozen"), detectors.NOTE)

    def test_black_later_in_play_fails(self):
        # The same black twenty seconds into the level is the world gone.
        pictures = drifting(200) + [BLACK] * 60 + drifting(20)
        found = checks(pictures, rate=10.0, log=play_log(30))
        self.assertEqual(found.get("black"), detectors.FAIL)
        self.assertEqual(found.get("frozen"), detectors.FAIL)

    def test_black_that_outlasts_the_opening_fails(self):
        # From the opening on, but still black twenty seconds after the level came into play.
        pictures = drifting(10) + [BLACK] * 200 + drifting(20)
        found = checks(pictures, rate=10.0, log=play_log(25))
        self.assertEqual(found.get("black"), detectors.FAIL)
        self.assertEqual(found.get("frozen"), detectors.FAIL)

    def test_every_level_of_a_run_opens(self):
        # Black Ops III's zombies come into play at the title's lobby and again at the level, after a stall.
        log = play_log(30, began=1.0, more="[i] stutters: in play at 20.000 s, watching\n")
        self.assertEqual(log.plays_from, [1.0, 20.0])
        self.assertAlmostEqual(log.in_play_at, 1.0)
        pictures = drifting(190) + [BLACK] * 60 + drifting(20)
        self.assertEqual(checks(pictures, rate=10.0, log=log).get("black"), detectors.NOTE)

    def test_a_frozen_picture_in_the_opening_that_is_not_black_fails(self):
        still = scene()
        pictures = drifting(10) + [still] * 60 + drifting(20)
        self.assertEqual(checks(pictures, rate=10.0, log=play_log(12)).get("frozen"), detectors.FAIL)


ZOMBIES_STATS = "[i] dw: kept stats_zm for 0009c12374867017, 240 bytes"


def zombies_log(seconds, down_at, more=""):
    """Black Ops III's zombies in play from 2 s: the scripted player goes down at `down_at` (the title keeps
    its zombies stats then), and `more` (a stall's lines) follows the line of that second."""
    rows = [f"[i] report: second {second}: 60 frames, 60 on time, the longest 17 ms; a frame"
            for second in range(seconds)]
    rows.insert(down_at, ZOMBIES_STATS + "\n" + more)
    return gamelog.parse(f"{ZOMBIES_STATS}\n[i] stutters: in play at 2.000 s, watching\n" + "\n".join(rows)
                         + f"\n[i] report: {60 * seconds} frames in {seconds} s, {60 * seconds} of them of the world\n")


class ZombiesGameOver(unittest.TestCase):
    """An idle scripted player goes down, and alone that ends the game: Game Over over a still picture."""

    def test_reads_when_the_game_ended(self):
        # The stats the title keeps as it loads, before play, are not the game's end; the first in play is.
        self.assertEqual(zombies_log(40, 20).game_over_at, 20.0)
        # Nor are those kept in a stall (the title's lobby, which comes into play and stops drawing the world).
        log = gamelog.parse("[i] stutters: in play at 2.000 s, watching\n"
                            "[w] STALL: no world frame since 2.100 s; what every thread is doing follows\n"
                            f"{ZOMBIES_STATS}\n"
                            "[w] STALL: over at 40.000 s, 37.9 s after the last world frame\n")
        self.assertIsNone(log.game_over_at)
        self.assertIsNone(play_log(30).game_over_at)

    def test_a_cut_of_the_opening_film_is_said_not_failed(self):
        # One picture between two black ones, 1 s after the level came into play (The Giant's film cuts so).
        black = np.zeros((HEIGHT, WIDTH, 3), np.uint8)
        pictures = [black] * 20 + [scene()] + [black] * 20
        self.assertEqual(checks(pictures, rate=10.0, log=zombies_log(40, 35)).get("flicker"), detectors.NOTE)
        # The same in the middle of play is a fault.
        play = drifting(20) + [cv2.add(scene(), 40)] + drifting(20)
        self.assertEqual(checks(play, rate=10.0, log=zombies_log(40, 35)).get("flicker"), detectors.FAIL)

    def test_flashes_are_remarked_from_the_player_going_down(self):
        t = detectors.Thresholds()
        log = zombies_log(40, 20)
        # Before the game ended nothing is changed; from 3.5 s ahead of the line the checks only remark.
        self.assertEqual(detectors.combat_start(None, log, t), 20.0 - t.down_lead)
        self.assertEqual(detectors.combat_start(10.0, log, t), 10.0)
        self.assertEqual(detectors.combat_start(19.0, log, t), 16.5)
        self.assertIsNone(detectors.combat_start(None, play_log(30), t))
        self.assertEqual(detectors.combat_start(12.0, None, t), 12.0)
        # A patch lit for one frame under it is a note, before it a fault: ten pictures a second, 2 s of lead.
        pictures = drifting(250)

        def flash_at(frame):
            lit = list(pictures)
            lit[frame] = PictureChecks.wedge(None, lit[frame])
            return lit

        start = detectors.combat_start(None, log, t)
        self.assertEqual(checks(flash_at(200), rate=10.0, log=log, offset=0.0, combat_from=start).get("local-flicker"),
                         detectors.NOTE)
        self.assertEqual(checks(flash_at(100), rate=10.0, log=log, offset=0.0, combat_from=start).get("local-flicker"),
                         detectors.FAIL)

    def test_frozen_under_the_game_over_screen_is_said_not_failed(self):
        # Ten pictures a second; the picture stands still from 25 s for four seconds.
        pictures = drifting(250) + [scene(2)] * 40 + drifting(20)
        self.assertEqual(checks(pictures, rate=10.0, log=zombies_log(40, 20)).get("frozen"), detectors.NOTE)
        # The same picture standing still before the player went down is a fault.
        self.assertEqual(checks(pictures, rate=10.0, log=zombies_log(40, 35)).get("frozen"), detectors.FAIL)

    def test_stall_after_the_game_ended_is_said_not_failed(self):
        stall = "[w] STALL: no world frame since 30.500 s; what every thread is doing follows"
        # The After Action Report and the lobby after the Game Over screen: no world to the end of the log.
        found = log_checks(zombies_log(31, 20, stall))
        self.assertEqual(found.get("stall"), detectors.NOTE)
        # In play, before the game ended, it is a fault.
        stall = ("[w] STALL: no world frame since 15.000 s; what every thread is doing follows\n"
                 "[w] STALL: over at 17.000 s, 2.0 s after the last world frame")
        rows = "\n".join(f"[i] report: second {second}: 60 frames, 60 on time, the longest 17 ms; a frame"
                         for second in range(40))
        log = gamelog.parse(f"[i] stutters: in play at 2.000 s, watching\n{stall}\n{rows}\n{ZOMBIES_STATS}\n"
                            "[i] report: 2400 frames in 40 s, 2400 of them of the world\n")
        self.assertEqual(log.game_over_at, 40.0)
        self.assertEqual(log_checks(log).get("stall"), detectors.FAIL)


LOG = """
===== new run, pid 1 =====
[i] android: MW2_FPS_LIMIT=60
[i] driver: libvulkan_freedreno.so from /data/user/0/app/files/drivers/turnip
[i] stutters: in play at 10.200 s, watching
{seconds}
[w] STUTTER 1: 2 blanks lost at 12.500 s -- 41.0 ms between world frames; the title presented late; of that, 30.1 ms reading new textures (3)
{tail}
"""


def log_of(rows, tail="[i] report: 5000 frames in 100 s, 4000 of them of the world"):
    lines = "\n".join(f"[i] report: second {second}: {made} frames, {made} on time, the longest {longest} ms; a frame"
                      for second, made, longest in rows)
    return gamelog.parse(LOG.format(seconds=lines, tail=tail))


def log_checks(log, **more):
    return {finding.check: finding.severity for finding in detectors.from_log(log, detectors.Thresholds(), **more)}


class LogChecks(unittest.TestCase):
    def test_reads_the_run(self):
        log = log_of([(second, 60, 17) for second in range(11, 100)])
        self.assertTrue(log.finished)
        self.assertEqual(log.driver, "libvulkan_freedreno.so")
        self.assertEqual(log.fps_limit, 60)
        self.assertAlmostEqual(log.in_play_at, 10.2)
        self.assertTrue(log.in_play(50.5))
        self.assertFalse(log.in_play(10.5))
        self.assertEqual(len(log.stutters), 1)
        self.assertTrue(log.stutters[0].textures)

    def test_steady_run_passes(self):
        found = log_checks(log_of([(second, 60, 17) for second in range(11, 100)]), expect_driver="bundled")
        self.assertEqual(found, {"pop-in": detectors.NOTE})

    def test_first_visit_is_said_not_failed(self):
        rows = [(second, 20 if second < 20 else 60, 400 if second < 20 else 17) for second in range(11, 100)]
        self.assertEqual(log_checks(log_of(rows)).get("first-visit"), detectors.NOTE)
        self.assertNotIn("pacing", log_checks(log_of(rows)))

    def test_slow_after_the_first_visit_fails(self):
        rows = [(second, 20 if second > 70 else 60, 17) for second in range(11, 100)]
        self.assertEqual(log_checks(log_of(rows)).get("pacing"), detectors.FAIL)

    def test_stall(self):
        tail = ("[w] STALL: no world frame since 60.000 s; what every thread is doing follows\n"
                "[w] STALL: over at 64.500 s, 4.5 s after the last world frame\n"
                "[i] report: 5000 frames in 100 s, 4000 of them of the world")
        log = log_of([(second, 60, 17) for second in range(11, 100)], tail)
        self.assertEqual(log_checks(log).get("stall"), detectors.FAIL)
        # A stall the scenario expects (a level loading) is not one.
        self.assertNotIn("stall", log_checks(log, exempt=((0.0, 65.0),)))

    def test_run_that_never_ended(self):
        tail = "[w] STALL: no world frame since 60.000 s; what every thread is doing follows"
        found = log_checks(log_of([(second, 60, 17) for second in range(11, 60)], tail))
        self.assertEqual(found.get("unfinished"), detectors.FAIL)
        self.assertEqual(found.get("stall"), detectors.FAIL)
        # A run somebody played and closed has no closing report either: analysing its recording does not fail on that.
        log = log_of([(second, 60, 17) for second in range(11, 60)], "")
        self.assertEqual(log_checks(log, by_hand=True).get("unfinished"), detectors.NOTE)

    def test_the_phones_own_driver_fails_a_run(self):
        text = LOG.format(seconds="", tail="[i] report: 5 frames in 1 s, 0 of them of the world")
        log = gamelog.parse(text + "[i] driver: the system's libvulkan.so\n")
        self.assertEqual(log.driver, "system")
        self.assertEqual(log_checks(log, expect_driver="bundled").get("driver"), detectors.FAIL)
        self.assertNotIn("driver", log_checks(log, expect_driver="system"))


class Locks(unittest.TestCase):
    def test_reserved_device(self):
        class Waited(Exception):
            pass

        def wait(seconds):
            raise Waited

        with tempfile.TemporaryDirectory() as folder:
            reservation = Path(folder) / "thor.next"
            reservation.write_text("DrawDrop\n")
            asleep = device.time.sleep
            device.time.sleep = wait
            try:
                # Free, and kept for somebody else: it is waited for, not taken.
                other = device.DeviceLock(folder, "thor", "VisualQA", "test")
                with self.assertRaises(Waited):
                    other.acquire(say=lambda text: None)
                self.assertFalse((Path(folder) / "thor.lock").exists())
                # The one it is kept for takes it and removes the reservation.
                named = device.DeviceLock(folder, "thor", "DrawDrop", "test")
                named.acquire(say=lambda text: None)
                self.assertTrue((Path(folder) / "thor.lock" / "owner.txt").is_file())
                self.assertFalse(reservation.exists())
                # Held: nobody else takes it.
                with self.assertRaises(Waited):
                    other.acquire(say=lambda text: None)
                named.release()
                self.assertFalse((Path(folder) / "thor.lock").exists())
            finally:
                device.time.sleep = asleep


class Scenarios(unittest.TestCase):
    def test_scripts(self):
        for scenario in scenarios.SUITE:
            # A scenario whose menus are steps has no script by the clock before its level.
            entries = [entry for entry in scenario.input_script().split(",") if entry]
            for entry in entries:
                parts = entry.split(":")
                self.assertIn(len(parts), (2, 3), entry)
                float(parts[0])
            times = [float(entry.split(":")[0]) for entry in entries]
            self.assertLess(max(times, default=0), scenario.seconds)
            # The walk a step writes counts its times from the moment the game reads it.
            written = [entry for entry in scenario.step_script().split(",") if entry]
            fired = [float(entry.split(":")[0]) for entry in entries + written if entry.split(":")[1] == "rt"]
            # The player fires in the fight alone: a shot's flash in the calm part would be taken for flicker.
            self.assertEqual(bool(fired), scenario.combat_from is not None)
            if not scenario.steps:
                self.assertTrue(all(at >= scenario.combat_from for at in fired))
            if not scenario.prepared:
                self.assertIn(scenario.game, scenarios.DISC_IMAGES)

    def test_a_level_is_walked_live_from_where_the_log_says_it_began(self):
        levels = [scenario for scenario in scenarios.SUITE if scenario.level is not None]
        self.assertTrue(levels)
        for scenario in levels:
            # The walk is not in the fixed script: its times would be the ones of a load that was another.
            self.assertNotIn("ly+", scenario.input_script())
            entries = [entry.split(":") for entry in scenario.live_script().split(",")]
            for parts in entries:
                self.assertIn(len(parts), (2, 3), parts)
                float(parts[0])
            self.assertTrue(any(parts[1] == "ly+" for parts in entries))
            fired = [float(parts[0]) for parts in entries if parts[1] == "rt"]
            self.assertTrue(all(at >= scenario.level_walk_from + scenario.combat_after for at in fired))
            # The title's lobby is the log's first level: the scenario's level is the `level`th line after it.
            log = gamelog.GameLog(plays_from=[6.3 + 20.0 * index for index in range(scenario.level + 1)])
            at = 6.3 + 20.0 * scenario.level
            self.assertEqual(scenario.judged_from(log), at)
            self.assertEqual(scenario.combat_at(log), at + scenario.combat_after)
            # Before the level is in play it is the scenario's own second.
            before = gamelog.GameLog(plays_from=[6.3 + 20.0 * index for index in range(scenario.level)])
            self.assertEqual(scenario.judged_from(before), scenario.play_from)

    def test_black_ops_iii_runs_in_the_app_that_is_set_up(self):
        bo3 = [scenario for scenario in scenarios.SUITE if scenario.game == "bo3"]
        self.assertEqual({scenario.name for scenario in bo3}, {"bo3-soe", "bo3-giant", "bo3-bots"})
        self.assertTrue(all(scenario.prepared for scenario in bo3))
        self.assertEqual(scenarios.named("bo3-giant").needs_pack, "The Giant")
        # What dims the picture or covers it is off in a run: the first-run help, the touch controls, the statistics.
        self.assertTrue(device.RUN_PREFS["seenGameHelp"])
        self.assertFalse(device.RUN_PREFS["touchControls"])
        self.assertFalse(device.RUN_PREFS["showStats"])


    def test_menu_steps_wait_for_screens_that_exist(self):
        for scenario in scenarios.SUITE:
            names = []
            for step in scenario.steps:
                self.assertNotIn(step.name, names)
                if step.after:
                    self.assertIn(step.after, names)
                self.assertTrue(step.wait or step.send or step.only_if, step.name)
                for entry in filter(None, step.send.split(",")):
                    # A console line (`!bots 6`) is a line of the live script of its own.
                    if entry.startswith("!"):
                        continue
                    parts = entry.split(":")
                    self.assertIn(len(parts), (2, 3), entry)
                    float(parts[0])
                names.append(step.name)
            if scenario.level is not None:
                # One step starts the level: the checks count the log's `in play at` from it.
                self.assertEqual(sum(step.starts_level for step in scenario.steps), 1, scenario.name)
        bots = scenarios.named("bo3-bots")
        # A step that follows a first run's menus only is made after the one that found them.
        self.assertTrue(any(step.after for step in bots.steps))
        # Start Game starts the match's load; the team intro stands still and Choose Class follows: the A that takes
        # the class begins play, so the intro's wait is never judged; the level's own walk is written after it.
        names = [step.name for step in bots.steps]
        self.assertEqual(names[-3:], ["Start Game", "team intro and loading", "Choose Class"])
        self.assertTrue(bots.steps[-1].begins_play)
        self.assertEqual(bots.steps[-2].wait, "choose class")


class OwnerFiles(unittest.TestCase):
    """The owner's installed app and its folders are never read unless the run says `--owner-files`."""

    class Phone:
        """A phone with a disc image and no pushed executables, that notes every path it is asked about."""
        asked = []

        def __init__(self, serial, suffix, *rest):
            pass

        def disc_image(self, game, names):
            return "/sdcard/Download/disc.iso"

        def has(self, path):
            self.asked.append(path)
            return False

        def owner_game(self, game):
            return f"/sdcard/Android/data/com.{game}.recomp/files/game"

    def record(self, name, owner_files):
        import argparse
        from unittest import mock

        self.Phone.asked = []
        arguments = argparse.Namespace(out=tempfile.mkdtemp(), suffix=".vq", owner_files=owner_files)
        with mock.patch.object(visualqa.phone, "Device", self.Phone):
            try:
                visualqa.record_on_device(scenarios.named(name), "flip", "serial", arguments)
            except RuntimeError as error:
                return str(error), list(self.Phone.asked)
        self.fail("the run went on without executables")

    def test_every_game_with_a_match_has_a_folder_to_push_to(self):
        for scenario in scenarios.SUITE:
            if not scenario.prepared:
                self.assertIn(scenario.game, scenarios.TEST_FILES)
                self.assertTrue(scenarios.TEST_FILES[scenario.game].startswith("/sdcard/Download/visualqa-"))

    def test_a_game_without_pushed_executables_stops_with_what_to_push_where_and_reads_nothing_of_the_owner(self):
        for name, game in (("mw2-bots", "mw2"), ("cod4-bots", "cod4"), ("mw3-bots", "mw3")):
            message, asked = self.record(name, owner_files=False)
            self.assertIn(f"/sdcard/Download/visualqa-{game}", message)
            self.assertIn("default.xex", message)
            self.assertIn("default_mp.xex", message)
            self.assertEqual(asked, [f"/sdcard/Download/visualqa-{game}/default.xex"])
            self.assertFalse(any("com.%s.recomp" % game in path for path in asked))

    def test_the_owner_s_folder_is_read_only_when_asked_for(self):
        message, asked = self.record("mw2-bots", owner_files=True)
        self.assertEqual(asked, ["/sdcard/Android/data/com.mw2.recomp/files/game/default.xex"])


class LentPackages(unittest.TestCase):
    """The lend of a test folder's content packages to the app's `dlc` folder (`Device.lend`, `Device.restore_lent`) on a
    phone that is a dictionary of files. On the Flip 2 a `mv` from Download to the app's folder is a copy (another
    inode, 6 to 22 s for 2 GB): with less free space than the file it ended short with exit status 0 and the old
    date (2 GB came out 1.3 GB), and a copy cut after 3 s left 1.3 GB in `dlc` that the harness's `mv` back put over
    the whole file in Download (3 December 2026, a file of random bytes of our own)."""
    HOME, DLC = "/sdcard/Download/visualqa-aw", "/sdcard/Android/data/app/files/dlc"
    PACKAGES = {"pk1": bytes(range(256)) * 40, "pk2": bytes(reversed(range(256))) * 30}

    class Phone(device.Device):
        """Only the commands a lend uses, on files in memory. A copy that runs out of room or is cut ends short and
        says nothing, as the phone's does."""
        def __init__(self, files, free=10 ** 12):
            self.files, self.free, self.cut_at = dict(files), free, None

        def shell(self, command, timeout=900):
            return ""

        def _size(self, path):
            return len(self.files[path]) if path in self.files else None

        def _sha(self, path):
            import hashlib
            return hashlib.sha256(self.files[path]).hexdigest() if path in self.files else None

        def _free(self, path):
            return self.free

        def _copy(self, source, target):
            data = self.files[source]
            self.files[target] = data[:self.cut_at] if self.cut_at is not None else data
            return True

        def _rename(self, source, target):
            self.files[target] = self.files.pop(source)

        def _remove(self, path):
            self.files.pop(path, None)

        def _read(self, path):
            data = self.files.get(path)
            return data.decode() if data else ""

        def _write(self, path, text):
            self.files[path] = text.encode()

        def _names(self, folder):
            return [path.rsplit("/", 1)[1] for path in self.files
                    if path.rsplit("/", 1)[0] == folder and not path.endswith(".part")]

    def phone(self, **arguments):
        files = {f"{self.HOME}/{name}": data for name, data in self.PACKAGES.items()}
        files[f"{self.HOME}/default.xex"] = b"xex"
        return self.Phone(files, **arguments)

    def home(self, phone):
        return {name: phone.files.get(f"{self.HOME}/{name}") for name in self.PACKAGES}

    def lent(self, phone):
        return {name: phone.files.get(f"{self.DLC}/{name}") for name in self.PACKAGES}

    def test_the_decisions(self):
        size = 2 << 30
        self.assertTrue(device.lend_room(size + device.LEND_MARGIN, size))
        self.assertFalse(device.lend_room(size + device.LEND_MARGIN - 1, size))
        self.assertFalse(device.lend_room(1_300_000_000, size))           # the run that lost 0.8 GB
        self.assertEqual(device.restore_choice(True, False), "keep")
        self.assertEqual(device.restore_choice(True, True), "keep")      # a whole file at home is never replaced
        self.assertEqual(device.restore_choice(False, True), "return")
        self.assertEqual(device.restore_choice(False, False), "lost")
        record = device.format_lent("/sdcard/Download/visualqa-aw", [("a" * 64, 7, "pk1"), ("b" * 64, 9, "pk2")])
        self.assertEqual(device.parse_lent(record), ("/sdcard/Download/visualqa-aw",
                                                     [("a" * 64, 7, "pk1"), ("b" * 64, 9, "pk2")]))
        self.assertIsNone(device.parse_lent("/sdcard/Download/visualqa-aw\n"))      # the marker of the mv harness

    def test_a_lend_and_the_restore_give_back_the_same_bytes(self):
        phone = self.phone()
        phone.lend(self.HOME, "/sdcard/Android/data/app/files")
        self.assertEqual(self.lent(phone), self.PACKAGES)
        self.assertEqual(self.home(phone), {"pk1": None, "pk2": None})
        self.assertIn(f"{self.HOME}/default.xex", phone.files)                  # the executables are not lent
        phone.restore_lent("/sdcard/Android/data/app/files")
        self.assertEqual(self.home(phone), self.PACKAGES)
        self.assertEqual(self.lent(phone), {"pk1": None, "pk2": None})
        self.assertNotIn(f"{self.DLC}/{device.LENT}", phone.files)
        self.assertFalse([path for path in phone.files if path.endswith(".part")])

    def test_less_free_space_than_the_file_needs_stops_the_lend_and_touches_nothing(self):
        # The packages are a few KB: the margin is the limit, one byte short of room for the first.
        phone = self.phone(free=device.LEND_MARGIN + len(self.PACKAGES["pk1"]) - 1)
        with self.assertRaises(device.LendError) as caught:
            phone.lend(self.HOME, "/sdcard/Android/data/app/files")
        self.assertIn("free space", str(caught.exception))
        self.assertEqual(self.home(phone), self.PACKAGES)
        self.assertEqual(self.lent(phone), {"pk1": None, "pk2": None})
        phone.restore_lent("/sdcard/Android/data/app/files")                     # what remove does next
        self.assertEqual(self.home(phone), self.PACKAGES)

    def test_a_copy_that_comes_out_short_is_not_taken_for_a_lend(self):
        phone = self.phone()
        phone.cut_at = 1000
        with self.assertRaises(device.LendError):
            phone.lend(self.HOME, "/sdcard/Android/data/app/files")
        self.assertEqual(self.home(phone), self.PACKAGES)                        # the source is never removed
        self.assertEqual(self.lent(phone), {"pk1": None, "pk2": None})
        self.assertFalse([path for path in phone.files if path.endswith(".part")])

    def test_a_partial_copy_left_by_a_cut_run_does_not_replace_the_whole_file_at_home(self):
        # The run cut after 3 s: the copy in dlc is short, the original is still whole, the marker says what was lent.
        phone = self.phone()
        phone.lend(self.HOME, "/sdcard/Android/data/app/files")
        phone.files[f"{self.HOME}/pk1"] = self.PACKAGES["pk1"]
        phone.files[f"{self.DLC}/pk1"] = self.PACKAGES["pk1"][:500]
        phone.restore_lent("/sdcard/Android/data/app/files")
        self.assertEqual(self.home(phone), {"pk1": self.PACKAGES["pk1"], "pk2": self.PACKAGES["pk2"]})
        self.assertEqual(self.lent(phone), {"pk1": None, "pk2": None})

    def test_a_whole_lent_copy_goes_back_where_the_folders_copy_is_missing_or_short(self):
        for home in (None, b"short"):
            phone = self.phone()
            phone.lend(self.HOME, "/sdcard/Android/data/app/files")
            if home is not None:
                phone.files[f"{self.HOME}/pk1"] = home
            phone.restore_lent("/sdcard/Android/data/app/files")
            self.assertEqual(self.home(phone), self.PACKAGES)

    def test_a_package_whole_in_neither_place_is_named_and_nothing_is_deleted(self):
        phone = self.phone()
        phone.lend(self.HOME, "/sdcard/Android/data/app/files")
        phone.files[f"{self.DLC}/pk2"] = self.PACKAGES["pk2"][:100]
        phone.files[f"{self.HOME}/pk2"] = self.PACKAGES["pk2"][:200]
        with self.assertRaises(device.LendError) as caught:
            phone.restore_lent("/sdcard/Android/data/app/files")
        self.assertIn("pk2", str(caught.exception))
        self.assertEqual(phone.files[f"{self.DLC}/pk2"], self.PACKAGES["pk2"][:100])
        self.assertEqual(phone.files[f"{self.HOME}/pk2"], self.PACKAGES["pk2"][:200])
        self.assertIn(f"{self.DLC}/{device.LENT}", phone.files)

    def test_a_return_that_runs_out_of_room_keeps_the_lent_copy_and_replaces_nothing(self):
        phone = self.phone()
        phone.lend(self.HOME, "/sdcard/Android/data/app/files")
        phone.files[f"{self.HOME}/pk1"] = b"short"
        phone.cut_at = 300
        with self.assertRaises(device.LendError):
            phone.restore_lent("/sdcard/Android/data/app/files")
        self.assertEqual(phone.files[f"{self.DLC}/pk1"], self.PACKAGES["pk1"])
        self.assertEqual(phone.files[f"{self.HOME}/pk1"], b"short")

    def test_a_marker_of_the_mv_harness_is_not_guessed_at(self):
        phone = self.phone()
        phone.files[f"{self.DLC}/{device.LENT}"] = (self.HOME + "\n").encode()
        phone.files[f"{self.DLC}/pk1"] = b"whatever"
        with self.assertRaises(device.LendError):
            phone.restore_lent("/sdcard/Android/data/app/files")
        self.assertEqual(phone.files[f"{self.DLC}/pk1"], b"whatever")


class FakeClock:
    """The time `visualqa.drive` and `screen.wait_for` read, one that only the script's own waits move."""
    def __init__(self):
        self.now = 0.0

    def monotonic(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds


class FakeTitle:
    """A title's match menus as a phone's screen reads them, for `visualqa.drive`: the lobby loads, the
    team menu opens at `team_at` and the title is frozen until `thaw_at` (the first-visit hold: the picture does
    not change, the presses are kept and made when it ends). An A on the team menu opens the class menu, or the
    dialog (the END GAME? dialog, or another screen: the entry the cursor is on) when the cursor stands on a wrong
    entry (`cursor_on_end_game`); an A in the dialog closes it (back to the team menu); an A on the class menu starts
    the match. The default texts are made up from what the K56's frames showed (a menu's words, in the order the
    recognition reads them); `texts` are what a phone's screen read, per title: no frame of a game is kept here."""
    TEXT = {
        "loading": "INTEL Waiting for other players Team Deathmatch",
        "team": "CHOOSE TEAM SPETSNAZ DELTA AUTO ASSIGN END GAME DOME Friends Back",
        "class": "CHOOSE CLASS GRENADIER FIRST RECON OVERWATCH SCOUT SNIPER RIOT CONTROL Spetsnaz Friends Back",
        "dialog": "CHOOSE TEAM SPETSNAZ DELTA END GAME? YES NO",
        "match": "Delta Force 20 TIC 99",
    }

    def __init__(self, clock, team_at, thaw_at, cursor_on_end_game=False, texts=None, first="team"):
        # `first` is the menu the match opens on: "team", or "class" for a title that has no team menu.
        self.clock, self.team_at, self.thaw_at, self.first = clock, team_at, thaw_at, first
        self.cursor_on_end_game = cursor_on_end_game
        self.TEXT = texts or FakeTitle.TEXT
        self.stage, self.queue, self.lines, self.stick_in_menu = "loading", 0, [], False

    def live(self, game, line):
        self.lines.append((self.clock.now, line))
        if line == "0:a":
            self.queue += 1
        elif "ly+" in line and self.stage != "match":
            self.stick_in_menu = True

    def text(self, device=None, folder=None):
        now = self.clock.now
        if self.stage == "loading" and now >= self.team_at:
            self.stage = self.first
        if now >= self.thaw_at:
            while self.queue and self.stage != "loading":
                self.queue -= 1
                if self.stage == self.first:
                    self.stage = "dialog" if self.cursor_on_end_game else ("class" if self.first == "team" else "match")
                elif self.stage == "dialog":
                    self.stage = self.first
                elif self.stage == "class":
                    self.stage = "match"
        return self.TEXT[self.stage]


class MatchMenuTests:
    """The step logic of a scenario whose team and class menus are steps (`scenarios._match_menus`), against the
    screens its title shows, with no phone. A title's class sets what its screens read as (`TEXTS`, and the reads
    of the Flip 2 probe runs of 3 December 2026 in `TEAM_READS`, `CLASS_READS` and `MATCH_READS`, the recognition's
    noise included: the phrases of the steps are checked against every one of them)."""
    SCENARIO = "mw3-bots"
    TEXTS = None
    MADE = ("team select", "class select", "in the match", "six bots")
    BOTS = True
    TEAM = "choose team"          # what the first menu's last read says when it was never left
    FIRST = "team"                # the menu the match opens on ("class": the title has no team menu)
    STEP, FAIL = "team select", "never left team select"
    PRESSES = 2                   # an A at each menu
    TEAM_READS = CLASS_READS = MATCH_READS = ()

    def title(self, clock, **arguments):
        return FakeTitle(clock, texts=self.TEXTS, first=self.FIRST, **arguments)

    def drive(self, title, clock):
        from unittest import mock

        class Run:
            plays = []

        stopped, made, started = [], [], []
        with mock.patch.object(screen, "read", title.text), mock.patch.object(screen, "time", clock), \
                mock.patch.object(visualqa, "time", clock):
            visualqa.drive(scenarios.named(self.SCENARIO), title, Run(), stopped, made, started)
        return stopped, made

    def presses(self, title):
        return [at for at, line in title.lines if line == "0:a"]

    def test_a_fast_phone_presses_once_at_each_menu_and_walks_in_the_match(self):
        clock = FakeClock()
        title = self.title(clock, team_at=5.0, thaw_at=0.0)
        stopped, made = self.drive(title, clock)
        self.assertEqual(stopped, [])
        self.assertEqual(made, list(self.MADE))
        self.assertEqual(len(self.presses(title)), self.PRESSES)
        self.assertFalse(title.stick_in_menu)
        self.assertEqual(title.stage, "match")

    def test_a_press_in_the_first_visit_hold_is_not_made_again_and_the_walk_waits_for_the_match(self):
        # The A12 run: the team menu is up at 58 s and the title frozen for 15 s.
        clock = FakeClock()
        title = self.title(clock, team_at=58.0, thaw_at=73.0)
        stopped, made = self.drive(title, clock)
        self.assertEqual(stopped, [])
        self.assertEqual(len(self.presses(title)), self.PRESSES)
        walked = [at for at, line in title.lines if "ly+" in line]
        self.assertTrue(walked and min(walked) >= 73.0)
        self.assertFalse(title.stick_in_menu)
        bots = [at for at, line in title.lines if line == "!bots 6"]
        if self.BOTS:
            # The six bots come 36 s after the walk, as the fixed script had them 36 s after its play.
            self.assertEqual(len(bots), 1)
            self.assertAlmostEqual(bots[0] - min(walked), 36.0, delta=2.0)
        else:
            self.assertEqual(bots, [])

    def test_a_15_s_hold_that_ends_while_the_press_is_waited_on_presses_once_per_menu(self):
        clock = FakeClock()
        title = self.title(clock, team_at=20.0, thaw_at=35.0)
        stopped, made = self.drive(title, clock)
        self.assertEqual(stopped, [])
        self.assertEqual(title.stage, "match")
        self.assertEqual(len(self.presses(title)), self.PRESSES)
        self.assertFalse(title.stick_in_menu)

    def test_a_hold_longer_than_a_wait_presses_again_and_still_ends_in_the_match(self):
        clock = FakeClock()
        title = self.title(clock, team_at=5.0, thaw_at=50.0)
        stopped, made = self.drive(title, clock)
        self.assertEqual(stopped, [])
        self.assertEqual(title.stage, "match")
        # The second press was taken by the class menu: the class step found the match and pressed nothing.
        self.assertEqual(len(self.presses(title)), 2)
        self.assertFalse(title.stick_in_menu)

    def test_a_cursor_on_a_wrong_entry_is_a_named_failure_and_no_stick_is_ever_sent(self):
        # The A11 / A12 runs of mw3-bots: the A opens the END GAME? dialog.
        clock = FakeClock()
        title = self.title(clock, team_at=58.0, thaw_at=73.0, cursor_on_end_game=True)
        stopped, made = self.drive(title, clock)
        self.assertEqual(len(stopped), 1)
        name, wanted, timeout, text = stopped[0]
        self.assertEqual(name, self.FAIL)
        # The second press closed the dialog (an A on NO): the team menu is what the screen read last.
        self.assertIn(self.TEAM, text)
        # At most two presses in all, and nothing else was written: the walk's stick never moved the menu.
        self.assertEqual(len(self.presses(title)), 2)
        self.assertFalse(any("ly+" in line for _, line in title.lines))
        self.assertEqual(made, [self.STEP])

    def test_a_team_menu_that_never_opens_fails_as_the_step_that_waits_for_it(self):
        clock = FakeClock()
        title = self.title(clock, team_at=1e9, thaw_at=0.0)
        stopped, made = self.drive(title, clock)
        self.assertEqual(len(stopped), 1)
        self.assertEqual(stopped[0][0], self.STEP)
        self.assertEqual(title.lines, [])

    def test_one_garbled_read_of_the_team_menu_is_not_the_menu_being_gone(self):
        # Two of six Thor runs of mw3-bots (mb-f1, mb-f3): one read of the team menu without its words took the
        # screen for a past one, nothing was pressed, and the walk's stick moved the cursor in the menu for 20 s.
        clock = FakeClock()

        class Garbled(FakeTitle):
            reads_of_team = 0

            def text(self, device=None, folder=None):
                text = super().text(device, folder)
                if self.stage == self.first:
                    self.reads_of_team += 1
                    if self.reads_of_team == 2:      # the read right after the wait saw the menu
                        return "menu"
                return text

        title = Garbled(clock, team_at=5.0, thaw_at=0.0, texts=self.TEXTS, first=self.FIRST)
        stopped, made = self.drive(title, clock)
        self.assertEqual(stopped, [])
        self.assertEqual(made, list(self.MADE))
        self.assertEqual(len(self.presses(title)), self.PRESSES)
        self.assertFalse(title.stick_in_menu)

    def test_a_menu_that_is_really_gone_is_listed_as_passed_without_a_press(self):
        clock = FakeClock()

        class Goes(FakeTitle):
            """The team menu is seen once (by the wait) and is gone on every read after: the title moved on by itself."""
            seen = False

            def text(self, device=None, folder=None):
                if self.seen:
                    self.stage = ("class" if self.first == "team" else "match") if self.stage in (self.first, "loading") \
                        else self.stage
                text = super().text(device, folder)
                if self.stage == self.first:
                    self.seen = True
                return text

        title = Goes(clock, team_at=5.0, thaw_at=0.0, texts=self.TEXTS, first=self.FIRST)
        stopped, made = self.drive(title, clock)
        self.assertEqual(stopped, [])
        self.assertEqual(made, [f"{self.STEP} (passed without a press)", *self.MADE[1:]])
        self.assertEqual(len(self.presses(title)), self.PRESSES - 1)

    def test_the_menus_phrases_hold_for_every_read_the_phone_had(self):
        menus = [step for step in scenarios.named(self.SCENARIO).steps if step.only_if]
        team, klass = menus if len(menus) == 2 else (None, menus[0])
        for text in self.TEAM_READS:
            self.assertTrue(screen.shows(text, team.wait), text)
            self.assertTrue(screen.shows(text, team.only_if), text)
            self.assertFalse(screen.shows(text, team.passed), text)
            self.assertFalse(screen.shows(text, klass.only_if), text)
        for text in self.CLASS_READS:
            self.assertTrue(screen.shows(text, klass.only_if), text)
            self.assertTrue(screen.shows(text, klass.wait), text)
            self.assertFalse(screen.shows(text, klass.passed), text)
            if team:
                self.assertTrue(screen.shows(text, team.passed), text)
                self.assertFalse(screen.shows(text, team.only_if), text)
        for text in self.MATCH_READS:
            # No read of the match is taken for a menu, and every one is a menu that is left.
            self.assertFalse(screen.shows(text, klass.only_if), text)
            self.assertTrue(screen.shows(text, klass.passed), text)
            if team:
                self.assertFalse(screen.shows(text, team.only_if), text)
                self.assertTrue(screen.shows(text, team.passed), text)

    def test_play_begins_at_the_second_the_game_read_the_match_walk(self):
        scenario = scenarios.named(self.SCENARIO)
        # The live scripts are written in the order of the steps that send one.
        sends = [step.name for step in scenario.steps if step.send]
        seconds = (55.43, 59.91, 78.5, 99.1)
        text = "\n".join(f"  {at} [i] input: live at {at} s: x" for at in seconds)
        self.assertEqual(visualqa.matched_at(scenario, sends, text), seconds[sends.index("in the match")])
        self.assertIsNone(visualqa.matched_at(scenario, sends, ""))
        self.assertIsNone(visualqa.matched_at(scenarios.named("mw3-survival"), [], text))

    def test_play_begins_at_the_log_time_when_the_scripts_clock_started_late(self):
        # bo3-bots on the Thor (4 December 2026): the title's input clock started 14.58 s after the log's, so
        # `input: live at 90.90 s` was written at 105.478 s of the run, after the first world frame at 94.849 s.
        scenario = scenarios.named("bo3-bots")
        sends = ["main menu", "Play Local", "Choose Class"]
        lines = [(19.167, 4.59), (24.047, 9.47), (105.478, 90.90)]
        text = "\n".join(f"  {at:.3f} [i] input: live at {on:.2f} s: x" for at, on in lines)
        self.assertEqual(visualqa.matched_at(scenario, sends, text), 105.478)
        # Not the second the line says: that is before the world frame, and the intro's standstill was judged as play.
        self.assertGreater(visualqa.matched_at(scenario, sends, text), 94.849)

    def test_the_scenario_has_no_walk_by_the_clock_and_its_menus_are_steps(self):
        scenario = scenarios.named(self.SCENARIO)
        self.assertNotIn("ly+", scenario.input_script())
        clocked = [float(entry.split(":")[0]) for entry in scenario.input_script().split(",") if entry]
        # By the clock only what comes before the match loads (the title, the lobby, Start Game).
        self.assertLess(max(clocked, default=0.0), 56.0)
        self.assertIn("ly+", scenario.step_script())
        self.assertNotIn("bots", scenario.console)
        self.assertEqual("six bots" in [step.name for step in scenario.steps], self.BOTS)


class Mw3MatchMenus(MatchMenuTests, unittest.TestCase):
    """mw3-bots, the first scenario made so: the texts are the K56's, made up from its frames."""


class GhostsMatchMenus(MatchMenuTests, unittest.TestCase):
    """ghosts-bots on the Flip 2 (probe run pg1, 3 December 2026): A on Auto-Assign, then on the first loadout; the
    bots are in the match from its start. The lobby's text stands for the wrong entry (Back): modelled, not read."""
    SCENARIO = "ghosts-bots"
    MADE = ("team select", "class select", "in the match")
    BOTS = False
    TEAM = "change team"
    TEXTS = {
        "loading": "menu team prison bre l want more control of your killstreak helicopter hop into the cockpit of an "
                   "aas 72x as a helo pilot",
        "team": "1 change team auto assign ghosts federation spectator back menu team deathmatch gain points by "
                "eliminating enemy players fir 3c czarn 75 dinu prison break",
        "class": "1 change loadout loadout 1 loadout 2 loadout 3 loadout 4 loadout 5 loadout 6 back primary menu sa 805 "
                 "m9a1 secondary lethal perks tactical assault strike package",
        "dialog": "menu 1 local play start match game setup create a soldier flip2 6416 disciplined friendly bots bot "
                  "difficulty enemy bots bot difficulty i start the match prison break team deathmatch back match "
                  "summary regular regular friends o",
        "match": "fu ded losing 100 score d aa sa 805 custom",
    }
    TEAM_READS = (
        "1 change team auto assign ghosts federation spectator back menu team deathmatch gain points by eliminating enemy players first team to 75 wins prison break",
        "1 change team auto assign ghosts federation spectator back menu team deathmatch rprujnr 3 by elirninacirjg err rny pl 1 fir 3c czarn cru 75 ding prison break",
        "1 change team auto assign ghosts federation spectator back menu plo team deathmatch gain prujrj 3 by elirnifl tinr j fir 3c czarn 75 dinu prison break",
    )
    CLASS_READS = (
        "1 change loadout loadout 1 loadout 2 loadout 3 loadout 4 loadout 5 loadout 6 back menu sa 805 m9a1 secondary lethal perks tactical assault strike package",
        "1 change loadout loadout 1 loadout 2 loadout 3 loadout 4 loadout 5 loadout 6 back primary menu sa 805 m9a1 secondary lethal perks tactical assault strike package",
    )
    MATCH_READS = (
        "fu ded losing 100 score d aa sa 805 custom", "100 score d raccta aa g e l losing", "racca 100 1 score el i team deathmatch",
        "", "menu", "ygnus xi tactical kr ife 0 03 s fp6 menu killcam respawn",
        "ur n aiiuface marathon ouickdraw extra tactical fully loaded", "menu kaijuface 2nd", "kai uface core ere",
        "ghudson yee haw 0 03 s ameli killed menu killcam respawn", "kaijuface yenu 0 0 2 b ciei losing",
        "lopez 20 20 1 2 killed by vepr 11 menu killcam respawn",
        "kaijuface marathona quickdraw extra tactica fully loaded 1 2 1 losing a ieb",
        "menu gvkaijuface reload 1 10 team deathmatch",
    )


class AwMatchMenus(MatchMenuTests, unittest.TestCase):
    """aw-match on the Flip 2 (probe run pa1): the team menu stood 38 s on screen. The lobby's text stands for the
    wrong entry (Back): modelled, not read."""
    SCENARIO = "aw-match"
    MADE = ("team select", "class select", "in the match")
    BOTS = False
    TEAM = "change team"
    TEXTS = {
        "loading": "menu a mot aitin team deathmatch crouch with the exo shield to cover your feet and get maximum protection",
        "team": "change team auto assi n sentinel atlas spectator team deathmatch gain points by eliminating enemy "
                "players first team to 75 points wins riot menu o friends",
        "class": "change loadout custom 2 custom 3 custom custom 5 custom 6 custom 7 custom 8 custom 9 custom 10 balanced "
                 "run and gun sniper support heavy asmi attachments foregrip advanced rifting red dot sight combat knife "
                 "attachments no attachments available wildcard i prinry gunfighter lightweight danger close cold "
                 "blooded perk 3 toughness exo ability exo stirn launcher semtex wildcard 3 menu scorestreak i uav",
        "dialog": "system link start game game setup create a class operator retreat team deathmatch menu select team "
                  "recommended max players 12 options summary flip2 friends back",
        "match": "tied menu asmi custom auto 45",
    }
    TEAM_READS = (
        "change team auto assi n sentinel atlas spectator team deathmatch gain points by eliminating enemy players first team to 75 points wins riot menu o friends",
        "change team auto assi n sentinel atlas spectator team deathmatch gain points by eliminating enemy players first team to 75 points wins riot ii o friends menu o",
        "change team auto assi n sentinel atlas spectator team deathmatch gain points by eliminating enemy players first team to 75 points wins riot friends menu back",
    )
    CLASS_READS = (TEXTS["class"],)
    MATCH_READS = (
        "tied menu asmi custom auto 45", "team deathmatch menu 45", "9 16 team deathmatch menu 45 nit", "tied menu 45 illii",
        "menu alibiij o tied 110 45", "8 56 team deathmatch menu 45", "tied ill 45", "8 29 tied me 45", "", "eer", "menu",
    )


class Mw2MatchMenus(MatchMenuTests, unittest.TestCase):
    """mw2-bots on the Flip 2 (probe run pm1): the recognition loses CHOOSE TEAM in some reads and garbles AUTO ASSIGN
    in others, never both. The END GAME? dialog of the wrong entry is modelled on Modern Warfare 3's: not read."""
    SCENARIO = "mw2-bots"
    TEAM = "auto assign"
    TEXTS = {
        "loading": "menu",
        "team": "menu choose team opfor tf 141 auto assign end game r ust back o",
        "class": "menu choose class grenadier 1 first recon overwatch scout sniper riot control back grenadier famas spas 12 "
                 "frag scavenger pro extra mags stun grenade x2 stopping power pro extra damage vs vehicles commando pro "
                 "no falling damage copycat",
        "dialog": "CHOOSE TEAM OPFOR TF 141 END GAME? YES NO",
        "match": "opfoc",
    }
    TEAM_READS = (
        "choose opfor muto mssign end game", "menu choose team opfor tf 141 auto assign end game r ust back o",
        "menu choose team opfor tf 141 auto assign end game back r ust 73", "choose n uto mssign end game",
        "choose team opfor tf 141 auto assign end game back o menu r ust",
    )
    CLASS_READS = (TEXTS["class"],)
    MATCH_READS = (
        "opfoc", "menu tie", "menu ft ib", "menu 8 55 tie", "menu", "menu tea m", "heo 4 g 36",
        "menu bot pike connected bot onyx connect f bot nettle connected bot marrow connected 8 28 tie", "menu losing",
        "menu ili 7 32 orjz ibo", "menu kill cam 0 00 4 respawn killed by col d bl ooded pro scrambler pt bling 1 20", "",
    )


class Cod4MatchMenus(MatchMenuTests, unittest.TestCase):
    """cod4-bots on the Flip 2 (probe run pc1). Never at the team menu does the recognition read both CHOOSE TEAM
    and AUTO ASSIGN wrongly; the class menu's perks (STOPPING POWER, MARTYRDOM) come back on a death screen of the
    match, so they are not a phrase. The wrong entry's dialog is modelled on Modern Warfare 3's: not read."""
    SCENARIO = "cod4-bots"
    TEAM = "opfor marines"
    TEXTS = {
        "loading": "",
        "team": "choose team opfor marines auto assign end game back menu sh",
        "class": "menu choose class ghost survivalist pointman marksman warfighter close quarters overwatch defender "
                 "sharpshooter accuracy damage fire rate back m16a4 grenade launcher no attachment grenade launcher "
                 "grenade launcher attachment stopping power increased bullet damage martyrdom drop a live grenade when "
                 "killed frag flashxl",
        "dialog": "CHOOSE TEAM OPFOR MARINES END GAME? YES NO",
        "match": "menu se s tied 0 0",
    }
    TEAM_READS = (
        "choose team opfor marines auto assign end game back menu sh", "choose team opfor marines end game back menu ash",
        "choose team opfor marines auto assiqn end game back menu ash", "choose team opfor marines auto assian end game back menu ash",
    )
    CLASS_READS = (TEXTS["class"],)
    MATCH_READS = (
        "l menu", "y menuy k 60", "menu se s tied 0 0", "menu efrur yyrerj", "menu ne bot umber 8 37", "jesper",
        "menu sw w 110 8 06 opping power martyrdom 60", "menu se s", "menu n ne e 110 se 8 30", "",
    )


class Bo1MatchMenus(MatchMenuTests, unittest.TestCase):
    """bo1-bots on the Flip 2 (probe run pb1): the multiplayer opens on CHOOSE CLASS and has no team menu; it stood
    50 s on screen, and the match's own screens read almost nothing. A wrong entry's screen is modelled as the menu
    staying (what it opens was not read)."""
    SCENARIO = "bo1-bots"
    MADE = ("class select", "in the match")
    BOTS = False
    FIRST = "class"
    STEP, FAIL = "class select", "never left class select"
    PRESSES = 1
    TEAM = "custom 1 custom 2"
    TEXTS = {
        "loading": "nuretovvn team deathmatch menu",
        "class": "menu choose class o custom 1 custom 2 custom 3 custom 4 custom 5 smg cqb assault lmg snt er b back frag "
                 "lightweight pro mp5k willy pete hardened pro select equipment tactical mask pro",
        "dialog": "menu choose class o custom 1 custom 2 custom 3 custom 4 custom 5 edit class back",
        "match": "menu wt rrm cm e delivcrv 8 12 r erl 600",
    }
    CLASS_READS = (
        "menu choose class custom 1 custom 2 custom 3 custom 4 custom 5 smg cqb assault lmg snt er 1b back frag 4 lightweight pro mp5k willy pete hardened pro s select equipment tactical mask pro",
        "menu choose class o custom 1 custom 2 custom 3 custom 4 custom 5 smg cqb assault lmg snwer b back frag lightweight pro mp5k willy pete hardened pro select equipment tactical mask pro",
        "choose class o custom 1 custom 2 custom 3 custom 4 custom 5 smg cqb assault lmg sniper b back frag lightweight pro mp5k willy pete hardened pro menu select equipment tactical mask pro",
        "menu choose class 0 custom 1 custom 2 custom 3 custom 4 custom 5 smg cqb assault lmg sniper b back frag 4 lightweight pro mp5k willy pete hardened pro s select equipment tactical mask pro",
    )
    MATCH_READS = (
        "ooe none", "", "menu", "menu wt rrm cm e delivcrv 8 12 r erl 600",
        "menu o oo o shotguns are only effective at short range hardline harde tactical m49k x espawn dmroche",
        "menu 3arc daa an g5c46 jrfi 900", "900", "726 menu preys a to 1000 900", "7 16 tied 1000",
    )


class WawMatchMenus(MatchMenuTests, unittest.TestCase):
    """waw-bots on the Flip 2 (probe run pw1): CHANGE TEAM (not CHOOSE TEAM), and the class menu's perks (FIREWORKS,
    MARTYRDOM, ORDNANCE TRAINING) are still in the read of the frame after it, so they are not phrases. The END GAME?
    dialog of the wrong entry is modelled on Modern Warfare 3's: not read."""
    SCENARIO = "waw-bots"
    TEAM = "wehrmacht red army"
    TEXTS = {
        "loading": "u game set60g team o eathmatch dome",
        "team": "menu change team wehrmacht red army auto assign end game back dome team deathmatch",
        "class": "choose class demolitionist infiltrator specialist pointman infantryman veteran avenger enforcer guardian "
                 "marksman primary weapon attributes accuracy damage range f fire rate mobility back rifle grenade no 74 st "
                 "attachm ent menu mi garand walther p38 tabun gas weapon attachment fireworks higher explosive weapon "
                 "damage martyrdom drop a live grenade when killed ordnance training decreases the reload",
        "dialog": "CHANGE TEAM WEHRMACHT RED ARMY END GAME? YES NO",
        "match": "s nw menu tied o o e d army fireworks martyrdom rd ance training cerzne l 9 54",
    }
    TEAM_READS = ("menu change team wehrmacht red army auto assign end game back dome team deathmatch",)
    CLASS_READS = (TEXTS["class"],)
    MATCH_READS = (
        "s nw menu tied o o e d army fireworks martyrdom rd ance training cerzne l 9 54", "menu", "menu sw w", "menu 9 24",
        "", "n ne e menu se 9 07", "menu e s sw w tied o o 9 03", "10 8 52", "w nw n menu ne bot tundra 130 10 8 41",
        "w nw n ne 130 10 menu 8 33", "menu se s sw w bot sable bot umber 130 20 8 24", "menu 621 bo vesper bot wren 140 30",
        "s menu sw w nw bot wren 150 30 bot vespe 8 08",
        "menu llcam respawn urrj j r special grenades x 3 as mask steady aim o oo o water cooler",
    )


class ScreenPhrases(unittest.TestCase):
    def test_and_binds_closer_than_or(self):
        menu = "CHOOSE TEAM SPETSNAZ DELTA END GAME"
        dialog = "CHOOSE TEAM SPETSNAZ END GAME? YES NO"
        match = "Delta Force 20"
        phrase = "choose class|!choose team&!yes no"
        self.assertFalse(screen.shows(menu, phrase))
        self.assertFalse(screen.shows(dialog, phrase))
        self.assertTrue(screen.shows(match, phrase))
        self.assertTrue(screen.shows("CHOOSE CLASS GRENADIER", phrase))

    def test_a_menu_known_by_several_words_is_absent_only_when_all_of_them_are(self):
        # `!a|b` is "no a, or b"; the step that takes a menu for gone needs "neither a nor b".
        menu = "choose team opfor marines auto assign end game back"
        words = "choose team|auto assign|opfor marines"
        self.assertTrue(screen.shows(menu, "!" + words))
        self.assertEqual(screen.absent(words), "!choose team&!auto assign&!opfor marines")
        self.assertFalse(screen.shows(menu, screen.absent(words)))
        self.assertFalse(screen.shows("choose team", screen.absent(words)))
        self.assertFalse(screen.shows("opfor marines", screen.absent(words)))
        self.assertTrue(screen.shows("menu se s tied 0 0", screen.absent(words)))
        self.assertTrue(screen.shows("", screen.absent(words)))


class ScreenText(unittest.TestCase):
    def test_words_are_found_to_the_letters_the_recognition_gets_wrong(self):
        text = "Multiplauer CHOOSE SPECIALIST SPECIAL There are nine different specialists PRESS To Erowse"
        self.assertTrue(screen.shows(text, "choose specialist"))
        self.assertTrue(screen.shows(text, "to browse"))
        self.assertFalse(screen.shows(text, "setup bots"))
        # Either of two, and a phrase that must be gone.
        self.assertTrue(screen.shows(text, "setup game|choose specialist"))
        self.assertTrue(screen.shows(text, "!change game mode"))
        self.assertFalse(screen.shows(text, "!choose specialist"))
        # Words the recognition joined.
        self.assertTrue(screen.shows("SETUPBOTS DESIRED TEAMSIZE", "desired team size"))


if __name__ == "__main__":
    unittest.main()
