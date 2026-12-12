"""Frames of a run and what is measured of each.

A run's picture comes from one of two places: a screen recording
(`adb shell screenrecord`, H.264, one video frame for each picture the display
showed) or the pictures the game writes itself (`MW2_DUMP_FRAMES`, PNM, exact
to the bit, one every so many frames). Both are read here one frame at a time
and reduced to a row of numbers; the detectors (detectors.py) work on the
rows alone, so a three minute recording is never held in memory.
"""
from dataclasses import dataclass, field
from pathlib import Path
import re

import cv2
import numpy as np

# The picture is measured at this size. A quarter of 1920x1080 keeps a
# 32 pixel block eight pixels wide and averages the encoder's noise away.
SMALL = (480, 270)
# Regions for the local checks: each a sixteenth of the frame's width and a
# ninth of its height, so square on a 16:9 screen.
CELLS = (16, 9)

# What the screen draws over the game, as fractions of the frame (left, top,
# right, bottom). The game's own counters and map change every frame and the
# app's touch controls never do; neither says anything about the world.
MASKS = {
    # A pad in the hand: the title's own HUD alone.
    "hud": [
        (0.00, 0.00, 0.17, 0.27),  # the minimap
        (0.00, 0.76, 0.17, 1.00),  # the score and the clock
        (0.66, 0.80, 1.00, 1.00),  # the weapon, its rounds and the grenades
        (0.28, 0.00, 0.72, 0.09),  # the compass and the kill feed's first line
    ],
    # The app's touch controls and its statistics line over that.
    "touch": [
        (0.00, 0.00, 0.54, 0.07),  # the statistics line
        (0.00, 0.07, 0.21, 0.31),  # LT, LB and the minimap under them
        (0.38, 0.03, 0.62, 0.13),  # the two arrows at the top
        (0.80, 0.00, 1.00, 0.30),  # MENU, RB and RT
        (0.80, 0.40, 1.00, 1.00),  # Y, X, B, A and the right stick's label
        (0.06, 0.60, 0.34, 1.00),  # the left stick, the score under it
        (0.66, 0.66, 0.80, 1.00),  # the right stick, the weapon's rounds
        (0.28, 0.00, 0.72, 0.09),
    ],
    "none": [],
}


def mask_image(name):
    """The pixels of a SMALL frame that are looked at: 1 where they are, 0 under a mask."""
    width, height = SMALL
    keep = np.ones((height, width), np.float32)
    for left, top, right, bottom in MASKS[name]:
        keep[int(top * height):int(np.ceil(bottom * height)), int(left * width):int(np.ceil(right * width))] = 0
    return keep


@dataclass
class Frame:
    index: int
    seconds: float
    picture: np.ndarray  # BGR, as recorded


def video_frames(path):
    """The frames of a recording in order, each with the time it was shown at."""
    capture = cv2.VideoCapture(str(path))
    if not capture.isOpened():
        raise OSError(f"cannot read the recording {path}")
    index = 0
    rate = capture.get(cv2.CAP_PROP_FPS) or 60.0
    while True:
        # The time has to be asked for before the frame is taken: afterwards
        # it is the next frame's.
        seconds = capture.get(cv2.CAP_PROP_POS_MSEC) / 1000.0
        taken, picture = capture.read()
        if not taken:
            break
        # A recording whose container gives no times is taken as evenly spaced.
        if index and seconds <= 0:
            seconds = index / rate
        yield Frame(index, seconds, picture)
        index += 1
    capture.release()


_DUMP_NUMBER = re.compile(r"(\d+)(?=\D*$)")
_FINISHED_FRAME = re.compile(r"^frame_\d+$")


def dump_frames(folder, times=None, frames_a_second=60.0):
    """The game's own pictures in a folder, in the order of the frame numbers in their names.

    The files carry no time: `times` gives a frame number's second of the
    run (the log says when some were written, gamelog.py). Without it a
    frame's number over the rate the run was held to stands in.
    """
    paths = [p for p in Path(folder).iterdir() if p.suffix.lower() in (".pnm", ".ppm", ".png", ".jpg", ".bmp")]
    # Beside the finished frames the game may have written its render
    # targets under longer names; only the frames are a picture of the screen.
    finished = [p for p in paths if _FINISHED_FRAME.match(p.stem)]
    paths = finished or paths

    def number(path):
        found = _DUMP_NUMBER.search(path.stem)
        return int(found.group(1)) if found else 0

    for index, path in enumerate(sorted(paths, key=number)):
        picture = cv2.imread(str(path), cv2.IMREAD_COLOR)
        if picture is None:
            continue
        seconds = times(number(path)) if times else number(path) / frames_a_second
        yield Frame(index, float(seconds), picture)


def frames_of(source, times=None):
    """The frames of a recording, of a folder of the game's own pictures, or of one picture."""
    source = Path(source)
    if source.is_dir():
        return dump_frames(source, times)
    if source.suffix.lower() in (".png", ".jpg", ".pnm", ".ppm", ".bmp"):
        picture = cv2.imread(str(source), cv2.IMREAD_COLOR)
        if picture is None:
            raise OSError(f"cannot read the picture {source}")
        return iter([Frame(0, 0.0, picture)])
    return video_frames(source)


@dataclass
class Measurements:
    """One row a frame, as arrays over the frames."""
    seconds: np.ndarray
    luma: np.ndarray          # mean brightness of what is looked at, 0-255
    cells: np.ndarray         # (frames, cells) mean brightness of each region
    texture: np.ndarray       # (frames, cells) how much each region varies inside
    colour: np.ndarray        # (frames, cells, 3) mean colour of each region
    change: np.ndarray        # mean difference from the frame before, 0-255
    moved: np.ndarray         # share of the pixels that differ from the frame before
    black: np.ndarray         # share of the pixels that are black
    dark_spread: np.ndarray   # standard deviation of the brightness of those black pixels
    white: np.ndarray         # share that are white
    darkest: np.ndarray       # the brightness 5% of the pixels are under
    spread: np.ndarray        # standard deviation of the brightness
    repeat: np.ndarray        # 1 where the frame is the one before it again
    flash: np.ndarray         # share of the frame in the largest patch that differed for this frame alone
    flash_moving: np.ndarray  # share of the frame that changed between the frames either side
    flash_x: np.ndarray       # where that patch is, as fractions of the frame
    flash_y: np.ndarray
    flash_wide: np.ndarray    # that patch's width and height as fractions of the frame's
    flash_high: np.ndarray
    flash_lit: np.ndarray     # 1 where the patch is brighter than in both neighbours, 0 where it is darker
    blocks: np.ndarray        # rectangles of one size standing out from their surround
    blocks_regular: np.ndarray  # how nearly they stand on one lattice, 0-1
    blocks_side: np.ndarray   # their side in pixels of a frame 1920 wide
    # How far the blocks moved since the frame before, together with what is round them, in pixels of a frame
    # 1920 wide (lattice_moved); NaN where this frame has no lattice or its blocks are not found so in the frame
    # before. The renderer's blocks stand on the frame's own grid; a wall of blocks moves with the picture.
    blocks_moved: np.ndarray
    size: tuple = (0, 0)
    extra: dict = field(default_factory=dict)

    def __len__(self):
        return len(self.seconds)

    def save(self, path):
        values = {name: getattr(self, name) for name in self.__dataclass_fields__ if name not in ("size", "extra")}
        np.savez_compressed(path, size=np.array(self.size), **values)

    @classmethod
    def load(cls, path):
        with np.load(path) as stored:
            values = {name: stored[name] if name in stored.files else np.zeros(len(stored["seconds"]), np.float32)
                      for name in cls.__dataclass_fields__ if name not in ("size", "extra")}
            return cls(size=tuple(int(v) for v in stored["size"]), **values)


# The block check works on the picture at half its size: a 32 pixel block of
# the scene is 16 to 24 pixels there, by how much smaller the scene is drawn.
BLOCK_PICTURE = (960, 540)
# A block stands out from what is round it by this much. The lattices
# recorded on the AYN Thor (Call of Duty 4's Bog, Modern Warfare 3's Dome,
# Modern Warfare 2's S.S.D.D.) step by 40 to 200; the encoder's own blocks by 2 to 6.
BLOCK_STEP = 24
BLOCK_SIDES = (8, 40)
# Wider than any block, so that a block is small beside it and the walls and
# sky round it are not.
_BLOCK_SURROUND = cv2.getStructuringElement(cv2.MORPH_RECT, (31, 31))
# A block fills the upright box round it and a round hole 0.79 of its own.
# The middle one of a frame's rectangles fills this much of its box or the
# frame has no lattice. Solar's honeycomb and its pipes, counted as lattices
# in 29 frames of three runs on the AYN Thor: 0.81 to 0.85. The lattices
# recorded, through the encoder's softened corners: Call of Duty 4's Bog
# 0.87 to 0.98 and Modern Warfare 2's S.S.D.D. 1.00, every frame; Modern
# Warfare 3's Dome 0.92 in the middle frame and 0.86 or more in 436 of the
# 477 frames counted before.
BLOCK_FILL = 0.86
# A wall of blocks a block's size moves with the picture, its blocks and what
# is round them together; the renderer's blocks stand on the frame's own grid,
# or come and go on it. lattice_moved looks for a frame's blocks in the frame
# before within this reach (pixels of BLOCK_PICTURE): walls of glass blocks
# recorded on the Retroid Pocket Flip 2 (two runs, 8 December 2026) moved 1 to
# 9 a frame while the view turned and the player walked.
BLOCK_REACH = 16
# The blocks were in the frame before when this share of them stood out the
# same way there, at one shift (those walls: 0.84 to 0.98 in 21 of their 23
# frames counted; Modern Warfare 3's Dome's lattice: 0.5 or less in 191 of
# its 244, new in its frame)...
BLOCK_KEPT = 0.8
# ...and what is round them (one block's side; their own pixels and two round
# them left out) is found there too, this alike (normalised correlation, at
# that shift or a pixel from it): those walls 0.86 to 0.99 in 19 of their 23
# frames counted, the other four 0.14 to 0.81.
BLOCK_REGION_ALIKE = 0.85
_BLOCK_EDGE = np.ones((5, 5), np.uint8)
# Blocks found a whole block along, across or down or both, within this many
# pixels, came and went on their grid and stood: Dome's lattice came back a
# block along in 2 frames, what was round it 0.86 and 0.88 alike.
BLOCK_STEP_SLACK = 3


def _on_a_lattice(centres, side):
    """How nearly positions fall at one spacing: 1 when they all do.

    Many spacings are tried and the best kept, which eight positions at
    random reach 0.7 with; the lattices recorded reach 0.94 to 1.00.
    Alternate columns of those are half a spacing apart, so spacings down
    to under one block's side are tried.
    """
    best = 0.0
    for spacing in np.arange(0.75 * side, 6.01 * side, 0.25):
        best = max(best, float(abs(np.exp(2j * np.pi * centres / spacing).mean())))
    return best


def block_picture(picture):
    """A picture as the block check reads it: grey, at BLOCK_PICTURE's size."""
    return cv2.cvtColor(cv2.resize(picture, BLOCK_PICTURE, interpolation=cv2.INTER_AREA), cv2.COLOR_BGR2GRAY)


def lattice_moved(before, grey, lattice, keep):
    """How far a frame's blocks moved since the frame before, what is round them with them, in pixels of a frame
    1920 wide; NaN where they are not found so in the frame before (they were not there, or what is round them
    did not go with them), and 0 where they are found a whole block along (BLOCK_STEP_SLACK).

    `before` and `grey` are the two frames (block_picture's), `lattice` block_lattice's last value for `grey`.
    The blocks are laid on what stood out the same way in the frame before at every shift within BLOCK_REACH;
    the shift that covers most of them (the shortest, of equal ones) must cover BLOCK_KEPT of them, and what is
    round them be found there, or a pixel from there, BLOCK_REGION_ALIKE alike.
    """
    if before is None or lattice is None:
        return float("nan")
    patches, labels, ids, side = lattice
    blocks = np.isin(labels, ids)
    downs, acrosses = np.nonzero(blocks)
    top, bottom, left, right = int(downs.min()), int(downs.max()) + 1, int(acrosses.min()), int(acrosses.max()) + 1
    reach = BLOCK_REACH
    stood_out = ((cv2.morphologyEx(before, patches, _BLOCK_SURROUND) >= BLOCK_STEP) & keep).astype(np.float32)
    around = cv2.copyMakeBorder(stood_out, reach, reach, reach, reach, cv2.BORDER_CONSTANT, value=0)
    covered = cv2.matchTemplate(around[top:bottom + 2 * reach, left:right + 2 * reach],
                                blocks[top:bottom, left:right].astype(np.float32), cv2.TM_CCORR) / float(blocks.sum())
    most = float(covered.max())
    if most < BLOCK_KEPT:
        return float("nan")
    downs, acrosses = np.nonzero(covered >= most - 1e-4)
    shortest = int(np.argmin(np.hypot(acrosses - reach, downs - reach)))
    across, down = int(acrosses[shortest]) - reach, int(downs[shortest]) - reach
    margin = int(round(side))
    height, width = grey.shape
    top, bottom = max(0, top - margin), min(height, bottom + margin)
    left, right = max(0, left - margin), min(width, right + margin)
    round_them = cv2.dilate(blocks.astype(np.uint8), _BLOCK_EDGE)[top:bottom, left:right] == 0
    region = grey[top:bottom, left:right].astype(np.float32)[round_them]
    padded = cv2.copyMakeBorder(before.astype(np.float32), reach + 1, reach + 1, reach + 1, reach + 1,
                                cv2.BORDER_REPLICATE)
    # The region's place in the frame before, and a pixel round it: rows and columns from top + down - 1.
    there = padded[top + down + reach:bottom + down + reach + 2, left + across + reach:right + across + reach + 2]
    alike = -1.0
    if region.std() > 0:
        for by_down in range(3):
            for by_across in range(3):
                was = there[by_down:by_down + bottom - top, by_across:by_across + right - left][round_them]
                if was.std() > 0:
                    alike = max(alike, float(np.corrcoef(region, was)[0, 1]))
    if alike < BLOCK_REGION_ALIKE:
        return float("nan")
    if max(abs(across), abs(down)) > BLOCK_STEP_SLACK and all(
            min(abs(step), abs(abs(step) - side)) <= BLOCK_STEP_SLACK for step in (across, down)):
        return 0.0
    return float(np.hypot(across, down)) * 1920 / BLOCK_PICTURE[0]


def block_lattice(grey, keep):
    """Blocks left out of a picture (block_picture's): how many, how nearly on a lattice, their side, and the
    lattice as lattice_moved takes it: the kind of patch (cv2.MORPH_BLACKHAT, darker, or TOPHAT), the patches'
    labels, the labels of its blocks and their side at this size (None where there is none).

    Scene blocks that were not drawn (or drawn black, or alone drawn) are
    upright rectangles of one size standing on the lines of one lattice.
    They are found as small patches darker or lighter than their surround,
    kept when filled rectangles of one size, and counted when they stand in
    at least three columns and three rows. A picture's own windows and
    letters are neither one size nor in rows and columns both; a wall of
    honeycomb and the slots of a grille are, and are not square as the
    renderer's blocks are (Solar: 23 by 21 and 13 by 9 at this size, where
    the lattices recorded are 15 to 18 a side and within 1 of square).
    Solar's honeycomb seen from further off, and a rack of round pipes
    there, are square and of a block's size, and are round: BLOCK_FILL.
    """
    best = (0, 0.0, 0.0, None)
    for patches in (cv2.MORPH_BLACKHAT, cv2.MORPH_TOPHAT):
        stands_out = cv2.morphologyEx(grey, patches, _BLOCK_SURROUND)
        found = ((stands_out >= BLOCK_STEP) & keep).astype(np.uint8)
        count, labels, boxes, centres = cv2.connectedComponentsWithStats(found, connectivity=4)
        if count < 7:
            continue
        boxes, centres = boxes[1:], centres[1:]
        wide, high, area = boxes[:, cv2.CC_STAT_WIDTH], boxes[:, cv2.CC_STAT_HEIGHT], boxes[:, cv2.CC_STAT_AREA]
        low, most = BLOCK_SIDES
        blocks = ((wide >= low) & (wide <= most) & (high >= low) & (high <= most) & (area >= 0.8 * wide * high)
                  & (np.maximum(wide, high) <= 2 * np.minimum(wide, high)))
        if blocks.sum() < 6:
            continue
        side_across, side_down = np.median(wide[blocks]), np.median(high[blocks])
        if abs(side_across - side_down) > 1.5:
            continue
        alike = blocks & (np.abs(wide - side_across) <= 2) & (np.abs(high - side_down) <= 2)
        number = int(alike.sum())
        if number <= best[0] or number < 6:
            continue
        if np.median(area[alike] / (wide[alike] * high[alike])) < BLOCK_FILL:
            continue
        across, down = centres[alike, 0], centres[alike, 1]
        columns = len(np.unique(np.round(across / side_across)))
        rows = len(np.unique(np.round(down / side_down)))
        if columns < 3 or rows < 3:
            continue
        # Across and down both: positions in one row are on a lattice across by chance one time in ten.
        regular = min(_on_a_lattice(across, side_across), _on_a_lattice(down, side_down))
        best = (number, regular, float(side_across) * 2,
                (patches, labels, np.flatnonzero(alike) + 1, float(side_across)))
    return best


# A pixel flashed when it differs from the frame before and the frame after
# by this much, the same way, while those two agree to within half of it.
# The whole-frame flash of Advanced Warfare's gamma fault was 13 levels; the
# sun shadow's wedge 60 to 200.
FLASH_STEP = 12
_FLASH_THICK = np.ones((5, 5), np.uint8)
# A thing that moves further in a frame than it is thick is a patch that
# differs from both neighbours too: a post or a shadow's band passing in a
# turn, the whole view at the frame a turn reverses in, a beam in a jump.
# Such a patch is in a neighbour, moved; a flash is in neither. The patch is
# looked for in both neighbours this far (across, down) either way, in
# pixels of SMALL: the fastest turn recorded moves the view 59 a frame at
# 60 frames a second, a jump 26.
FLASH_REACH = (72, 40)
# It moved when one neighbour, with the patch moved, differs from it by under
# this share of what it differs by where it stands. Posts, bands and a
# reversing view measured 0.13 to 0.60; a sun shadow lost for a frame and a
# frame with half the world undrawn 0.93 to 0.96.
FLASH_MOVED = 0.7
# And is the same shapes there, not only nearer in brightness, as a darker
# wall is to a patch gone black: the two agree by this much (a correlation;
# the moved ones measured 0.44 to 0.99 at their place, a flat patch 0.18).
FLASH_MOVED_ALIKE = 0.35
# The largest patches of a frame are tried in turn: behind a post that moved
# there may be a patch that flashed.
FLASH_PATCHES = 4
# What `flash` returns, in the order of the rows it is kept in.
FLASH_ROWS = ("flash", "flash_moving", "flash_x", "flash_y", "flash_wide", "flash_high", "flash_lit")
# A post, a pillar or a wall's edge the player strafes past close moves
# further in a frame than FLASH_REACH looks, and is in neither neighbour: an
# upright band from the top of the picture down most of it, narrow, while
# the view moves. Four such patches on Riot and Solar (34 to 96 pixels of
# SMALL wide, 192 to 252 high, from the top, with 0.26 to 0.73 of the picture
# moving) were failed for flashes; a patch that flashed is not shaped so.
FLASH_BAND_HIGH = 0.7     # of the picture's height, from its top
FLASH_BAND_WIDE = 0.25    # of its width at most
FLASH_BAND_MOVING = 0.2   # share of the picture that changed between the neighbours


def _upright_band(box, seen, moving):
    """Whether a patch is a near post or edge passing: a narrow band from the top down, the view moving.

    The top is the lowest of the first rows seen in its columns: the HUD may cover the picture's own."""
    left, top, wide, high = box
    columns = seen[:, left:left + wide]
    shown = columns.any(axis=0)
    return (moving >= FLASH_BAND_MOVING and shown.any() and top <= int(columns.argmax(axis=0)[shown].max()) + 2
            and high >= FLASH_BAND_HIGH * seen.shape[0] and wide <= FLASH_BAND_WIDE * seen.shape[1])


def _flashed_patches(before, frame, after, seen):
    """The thick patches of `frame` that differ from both neighbours alike, the largest first: (pixels, x, y, box)."""
    rise = frame - before
    fall = frame - after
    apart = np.abs(before - after)
    least = np.where(np.sign(rise) == np.sign(fall), np.minimum(np.abs(rise), np.abs(fall)), 0)
    flashed = ((least >= FLASH_STEP) & (apart <= 0.5 * least) & seen).astype(np.uint8)
    thick = cv2.morphologyEx(flashed, cv2.MORPH_OPEN, _FLASH_THICK)
    count, _, boxes, centres = cv2.connectedComponentsWithStats(thick, connectivity=8)
    patches = [(int(boxes[index, cv2.CC_STAT_AREA]), float(centres[index, 0]), float(centres[index, 1]),
                tuple(int(value) for value in boxes[index, :4])) for index in range(1, count)]
    return sorted(patches, reverse=True)[:FLASH_PATCHES]


def _moved_from(neighbour, frame, box, seen):
    """Whether what `frame` has in `box` is in `neighbour` at another place within reach."""
    left, top, wide, high = box
    # A little of what is round the patch goes with it: its edges are what place it.
    left, top = max(0, left - 4), max(0, top - 4)
    right, bottom = min(frame.shape[1], left + wide + 8), min(frame.shape[0], top + high + 8)
    across, down = FLASH_REACH
    around = cv2.copyMakeBorder(neighbour, down, down, across, across, cv2.BORDER_REPLICATE)
    around = around[top:bottom + 2 * down, left:right + 2 * across]
    patch = frame[top:bottom, left:right]
    # What the HUD covers stands still while the world moves under it, and is left out
    # (a pillar passing behind the minimap was a patch that flashed).
    looked = seen[top:bottom, left:right]
    differs = cv2.matchTemplate(around, patch, cv2.TM_SQDIFF, mask=looked.astype(np.float32))
    least, _, (place_across, place_down), _ = cv2.minMaxLoc(differs)
    if least >= FLASH_MOVED * FLASH_MOVED * float(differs[down, across]):
        return False
    there = around[place_down:place_down + patch.shape[0], place_across:place_across + patch.shape[1]]
    if there[looked].std() == 0 or patch[looked].std() == 0:
        return False
    return float(np.corrcoef(there[looked], patch[looked])[0, 1]) >= FLASH_MOVED_ALIKE


def flash(before, frame, after, seen):
    """The largest patch that was different for this one frame, as a share of the frame, and where.

    Things moving across the picture differ from both neighbours too, but in
    thin lines along their edges: only patches at least five pixels thick
    (twenty of the screen's) are kept, and of those only the ones that are
    in neither neighbour at another place (FLASH_REACH): a post passing in
    a turn is, and so is the whole view at a hit's jolt. A post passed too
    close to be found there is left out by its shape (_upright_band). The
    share of the picture that changed between the two neighbours is returned
    beside it, for the detector to ask more of a frame in a fast turn.
    """
    moving = float((np.abs(before - after)[seen] > 6).mean())
    for pixels, across, down, box in _flashed_patches(before, frame, after, seen):
        if _moved_from(before, frame, box, seen) or _moved_from(after, frame, box, seen):
            continue
        if _upright_band(box, seen, moving):
            continue
        height, width = frame.shape
        left, top, wide, high = box
        lit = float((2 * frame - before - after)[top:top + high, left:left + wide].mean() > 0)
        return (pixels / float(seen.sum()), moving, across / width, down / height, wide / width, high / height, lit)
    return 0.0, moving, 0.0, 0.0, 0.0, 0.0, 0.0


def measure(frames, mask="hud", progress=None):
    """Reads every frame once and returns its measurements."""
    keep = mask_image(mask)
    seen = keep > 0
    kept = float(keep.sum())
    block_keep = cv2.resize(keep, BLOCK_PICTURE, interpolation=cv2.INTER_NEAREST) > 0
    cell_weight = cv2.resize(keep, CELLS, interpolation=cv2.INTER_AREA)
    # A region more than half under a mask says too little to be judged.
    cell_seen = cell_weight >= 0.5
    safe_weight = np.where(cell_weight > 0, cell_weight, 1)
    rows = {name: [] for name in Measurements.__dataclass_fields__ if name not in ("size", "extra")}
    # The last two frames that differed from the one before them, with their
    # rows: a game at 30 frames a second is recorded twice a frame, and a
    # flash is one frame of the game's, not of the recording's.
    earlier = None
    last = None
    last_row = None
    size = (0, 0)
    # The frame before as the block check reads it, to say how far this frame's blocks moved.
    block_before = None
    for row, frame in enumerate(frames):
        picture = frame.picture
        size = (picture.shape[1], picture.shape[0])
        small_colour = cv2.resize(picture, SMALL, interpolation=cv2.INTER_AREA)
        small = cv2.cvtColor(small_colour, cv2.COLOR_BGR2GRAY).astype(np.float32)
        masked = small * keep
        rows["seconds"].append(frame.seconds)
        rows["luma"].append(float(masked.sum()) / kept)
        means = cv2.resize(masked, CELLS, interpolation=cv2.INTER_AREA) / safe_weight
        squares = cv2.resize(masked * small, CELLS, interpolation=cv2.INTER_AREA) / safe_weight
        rows["cells"].append(np.where(cell_seen, means, np.nan).ravel())
        rows["texture"].append(np.where(cell_seen, np.sqrt(np.maximum(squares - means * means, 0)), np.nan).ravel())
        colour = cv2.resize(small_colour.astype(np.float32) * keep[:, :, None], CELLS, interpolation=cv2.INTER_AREA)
        rows["colour"].append((colour / safe_weight[:, :, None]).reshape(-1, 3))
        values = small[seen]
        dark = values[values < 16]
        rows["black"].append(float(dark.size / values.size))
        rows["dark_spread"].append(float(dark.std()) if dark.size else 0.0)
        rows["white"].append(float((values > 235).mean()))
        rows["darkest"].append(float(np.percentile(values, 5)))
        rows["spread"].append(float(values.std()))
        for name in FLASH_ROWS:
            rows[name].append(0.0)
        if last is None:
            change, moved = 0.0, 0.0
        else:
            difference = np.abs(small - last)[seen]
            change, moved = float(difference.mean()), float((difference > 6).mean())
        rows["change"].append(change)
        rows["moved"].append(moved)
        # The encoder writes a picture that did not change again with a
        # difference of a few hundredths of a level and no pixel moved.
        repeated = last is not None and moved == 0.0 and change < 0.1
        rows["repeat"].append(1.0 if repeated else 0.0)
        if not repeated:
            if earlier is not None:
                found = flash(earlier, last, small, seen)
                for name, value in zip(FLASH_ROWS, found):
                    rows[name][last_row] = value
            earlier, last, last_row = last, small, row
        block_grey = block_picture(picture)
        number, regular, side, lattice = block_lattice(block_grey, block_keep)
        rows["blocks"].append(number)
        rows["blocks_regular"].append(regular)
        rows["blocks_side"].append(side)
        rows["blocks_moved"].append(lattice_moved(block_before, block_grey, lattice, block_keep))
        block_before = block_grey
        if progress and row % 600 == 0:
            progress(frame)
    arrays = {name: np.array(values, np.float32) for name, values in rows.items()}
    arrays["seconds"] = np.array(rows["seconds"], np.float64)
    return Measurements(size=size, **arrays)


def pictures_at(source, indices):
    """The frames with these indices, read again from the source: {index: picture}."""
    wanted = set(int(i) for i in indices)
    found = {}
    if not wanted:
        return found
    last = max(wanted)
    for frame in frames_of(source):
        if frame.index in wanted:
            found[frame.index] = frame.picture
        if frame.index >= last:
            break
    return found
