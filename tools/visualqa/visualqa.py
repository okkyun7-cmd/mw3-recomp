#!/usr/bin/env python3
"""Records a run of the game and checks every frame of it.

    visualqa.py suite --device thor --device flip --apks <folder>   every standard scenario (also: --suite)
    visualqa.py run <scenario> --device flip --apks <folder>        one of them
    visualqa.py windows <scenario> -- <game command>                the same from a Windows build's own frames
    visualqa.py analyse <recording or folder of frames>... [--log game.log]
    visualqa.py calibrate [calibration.json] --root <folder>        precision and recall on the labelled set
    visualqa.py list

It prints PASS or FAIL for each run with the faults found and where their
pictures were saved, and exits 1 when any run failed. docs/visualqa.md has
the checks, their numbers and how they were measured.

Needs Python 3.10, numpy and opencv-python (`pip install --user numpy opencv-python`).
"""
import argparse
import dataclasses
from concurrent.futures import ThreadPoolExecutor
import json
import re
import os
from pathlib import Path
import shutil
import subprocess
import sys
import threading
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))

import cv2  # noqa: E402
import numpy as np  # noqa: E402

import detectors  # noqa: E402
import device as phone  # noqa: E402
import frames  # noqa: E402
import gamelog  # noqa: E402
import scenarios  # noqa: E402
import screen  # noqa: E402

# The most pictures kept for one run: a run that fails on every frame is
# explained by its first few.
MOST_PICTURES = 24
PICTURE_WIDTH = 640


def say(text):
    print(text, flush=True)


def save_pictures(source, findings, folder, stem):
    """Writes each finding's frame between the frames before and after it; returns {frame: file}."""
    wanted = [finding for finding in findings if finding.frame >= 0]
    # The failures first, then by time, so the limit drops remarks before faults.
    wanted.sort(key=lambda finding: (finding.severity != detectors.FAIL, finding.seconds))
    wanted = wanted[:MOST_PICTURES]
    rows = set()
    for finding in wanted:
        rows.update((finding.frame - 1, finding.frame, finding.frame + 1))
    pictures = frames.pictures_at(source, [row for row in rows if row >= 0])
    saved = {}
    folder.mkdir(parents=True, exist_ok=True)
    for finding in wanted:
        strip = []
        for row in (finding.frame - 1, finding.frame, finding.frame + 1):
            picture = pictures.get(row)
            if picture is None:
                continue
            height = int(picture.shape[0] * PICTURE_WIDTH / picture.shape[1])
            strip.append(cv2.resize(picture, (PICTURE_WIDTH, height), interpolation=cv2.INTER_AREA))
        if not strip:
            continue
        sheet = np.hstack(strip)
        cv2.putText(sheet, f"{finding.check} at {finding.seconds:.1f} s: before, the frame, after", (8, 22),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 255), 2)
        path = folder / f"{stem}_{finding.check}_{finding.seconds:07.2f}s_f{finding.frame}.jpg"
        cv2.imwrite(str(path), sheet, [cv2.IMWRITE_JPEG_QUALITY, 80])
        saved[finding.frame] = path
    return saved


def measured(source, mask, cache, times=None):
    """A source's measurements, read from beside the report when they were taken before."""
    if cache and cache.is_file() and cache.stat().st_mtime >= Path(source).stat().st_mtime:
        return frames.Measurements.load(cache)
    began = time.monotonic()
    taken = frames.measure(frames.frames_of(source, times), mask)
    if cache:
        cache.parent.mkdir(parents=True, exist_ok=True)
        taken.save(cache)
    say(f"  measured {len(taken)} frames of {Path(source).name} in {time.monotonic() - began:.0f} s")
    return taken


def examine(recordings, out, log=None, dumps=None, mask="hud", assume_play=True, combat_from=None, play_from=0.0,
            expect_driver=None, thresholds=None, by_hand=False, over_at=None, rain=False, levels=0,
            view_jumps=False, stopped=(), block_wall=False):
    """Checks a run's recordings (file, seconds of the run at its start), frames and log; returns the report."""
    thresholds = thresholds or detectors.Thresholds()
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    # Everything before the scenario's play is a menu or a loading screen by its own account,
    # and everything after its level is over a results screen.
    exempt = ((0.0, play_from),) if play_from else ()
    # A zombies game that ended: from the player going down the screen shows no world a flash can be judged in.
    combat_from = detectors.combat_start(combat_from, log, thresholds)
    if over_at is not None:
        exempt += ((over_at, float("inf")),)
    findings = []
    pictures = {}
    covered = -1.0
    for index, (recording, offset) in enumerate(recordings):
        # A folder of the game's own frames is placed by the log's lines of when each was written.
        times = log.dump_seconds if log is not None and Path(recording).is_dir() else None
        m = measured(recording, mask, out / f"measurements_{index}.npz", times)
        context = detectors.Context(log=log, offset=offset, assume_play=assume_play, combat_from=combat_from,
                                    exempt=exempt, rain=rain, view_jumps=view_jumps, block_wall=block_wall)
        found = detectors.from_pictures(m, context, thresholds)
        # Segments overlap by a few seconds; what the one before saw is not said twice.
        found = [finding for finding in found if finding.seconds > covered]
        if len(m):
            covered = offset + float(m.seconds[-1])
        saved = save_pictures(recording, found, out / "pictures", f"rec{index}")
        for finding in found:
            findings.append(finding)
            if finding.frame in saved:
                pictures[id(finding)] = saved[finding.frame]
    if dumps:
        # The game's own frames are exact and bare of the encoder, but seconds
        # apart: they answer the checks one picture can.
        m = measured(dumps, mask, out / "measurements_frames.npz", log.dump_seconds if log else None)
        context = detectors.Context(log=log, assume_play=assume_play, exempt=exempt)
        found = detectors.blocks(m, context, thresholds) + detectors.blank(m, context, thresholds)
        seen = {(finding.check, int(finding.seconds)) for finding in findings}
        found = [finding for finding in found if (finding.check, int(finding.seconds)) not in seen]
        saved = save_pictures(dumps, found, out / "pictures", "frame")
        for finding in found:
            finding.text += " (in the game's own frame)"
            findings.append(finding)
            if finding.frame in saved:
                pictures[id(finding)] = saved[finding.frame]
    if log is not None:
        findings += detectors.from_log(log, thresholds, expect_driver, exempt, by_hand, levels)
    for name, wanted, timeout, text in stopped:
        findings.append(detectors.Finding(
            "step", detectors.FAIL, 0.0,
            f"the menu script stopped at its step \"{name}\": the screen did not show \"{wanted}\" in {timeout:g} s "
            f"(it read: {text[:160]})"))
    findings.sort(key=lambda finding: (finding.severity != detectors.FAIL, finding.seconds))
    report = {
        "verdict": detectors.verdict(findings),
        "findings": [dict(finding.as_dict(), picture=str(pictures.get(id(finding), ""))) for finding in findings],
        # What a recording kept for the labelled set needs to be checked again as it was here.
        "recordings": [{"file": Path(recording).name, "offset": round(offset, 2)} for recording, offset in recordings],
        "play_from": play_from, "combat_from": combat_from,
    }
    if log is not None:
        rates = [row.frames for row in log.seconds]
        report["log"] = {
            "driver": log.driver, "graphics": log.graphics, "finished": log.finished,
            "seconds_in_play": len(rates), "in_play_at": log.in_play_at,
            "frames_a_second": round(sum(rates) / len(rates), 1) if rates else 0,
            "longest_frame_ms": max((row.longest_ms for row in log.seconds), default=0),
            "stutters": len(log.stutters), "stalls": len(log.stalls),
        }
    return report


def write_report(report, out, name):
    out = Path(out)
    lines = [f"{report['verdict']}  {name}"]
    facts = report.get("log")
    if facts:
        lines.append(f"  log: {facts['frames_a_second']} frames a second over {facts['seconds_in_play']} s of play, "
                     f"the longest frame {facts['longest_frame_ms']} ms, driver {facts['driver'] or 'not said'}")
    for finding in report["findings"]:
        where = f"  -> {finding['picture']}" if finding["picture"] else ""
        lines.append(f"  {finding['severity']:4s} {finding['check']:13s} {finding['seconds']:7.1f} s  {finding['text']}{where}")
    if len(report["findings"]) == 0:
        lines.append("  nothing found")
    text = "\n".join(lines)
    (out / "report.txt").write_text(text + "\n", encoding="utf-8")
    (out / "report.json").write_text(json.dumps(dict(report, name=name), indent=1), encoding="utf-8")
    say(text)
    return text


# ---- runs on a phone


def stays(target, phrase, reads=2, gap=0.7):
    """Whether the screen still shows `phrase` on `reads` more reads, `gap` s apart: one read of a frame the
    recognition garbled (a menu's words lost) must not decide that a menu is gone or that another is there."""
    for _ in range(reads):
        time.sleep(gap)
        if not screen.shows(screen.read(target), phrase):
            return False
    return True


def wait_stable(target, phrase, timeout):
    """`screen.wait_for`, but a screen that shows the phrase in one read only counts when `stays` shows it on the
    next ones too; (whether it did before `timeout` s, the last text read)."""
    deadline = time.monotonic() + timeout
    while True:
        shown, text = screen.wait_for(target, phrase, max(0.0, deadline - time.monotonic()))
        if not shown:
            return False, text
        if stays(target, phrase):
            return True, text
        if time.monotonic() >= deadline:
            return False, text


def drive(scenario, target, clock, stopped, made, started, sends=None):
    """The menus of a scenario, step by step as the screen shows each one, then the walk of its level.

    A step that waits for a screen that does not come in its time stops the script: `stopped` gets its name and
    what the screen said (the run is then reported as failed at that step); `made` lists the steps made, in order
    (a step whose menu was already gone on every read is listed as "<name> (passed without a press)", so a PASS
    has the same list whichever way the menus went), `started` the count of levels in play when the step that
    starts the level was made, and `sends` (when given) the name of the step of each live script written, in
    order: the game logs each one as `input: live at <second> s`."""
    def live(step, script):
        target.live(scenario.game, script)
        if sends is not None:
            sends.append(step.name)

    for step in scenario.steps:
        if step.after and step.after not in made:
            continue
        label = step.fail or step.name
        try:
            if step.wait:
                shown, text = screen.wait_for(target, step.wait, step.timeout)
                if not shown:
                    stopped.append((step.name, step.wait, step.timeout, screen.normalise(text)))
                    return
            if step.passed:
                # Sent, then the screen must show `passed` within `passed_timeout` s; a press that fell in the
                # title's first-visit hold is kept and made when it ends, so the screen is given that long before
                # the press is made again, at most `repeat` presses in all. A screen that is already past the
                # step (`only_if` not shown at the start, and not on the next reads either) is not pressed. A menu
                # that is not left in time is the run's failure, named, whatever the scene was after it.
                pressed, left, text = 0, None, ""
                while pressed < max(step.repeat, 1):
                    if not pressed and step.only_if:
                        text = screen.read(target)
                        if not screen.shows(text, step.only_if) and stays(target, screen.absent(step.only_if), reads=3):
                            text = screen.read(target)
                            left = screen.shows(text, step.passed)
                            made.append(f"{step.name} (passed without a press)")
                            break
                    if step.starts_level:
                        started.append(len(clock.plays))
                    if step.send:
                        live(step, step.send)
                    if not pressed:
                        made.append(step.name)
                    pressed += 1
                    left, text = wait_stable(target, step.passed, step.passed_timeout)
                    if left:
                        break
                if not left:
                    stopped.append((label, step.passed, step.passed_timeout, screen.normalise(text)))
                    return
                time.sleep(step.settle)
                continue
            # A step with `only_if` is made while the screen shows it, up to `repeat` times (a first run has
            # several screens of the same kind); any other step once.
            sent = 0
            while sent < max(step.repeat, 1):
                if step.only_if and not screen.shows(screen.read(target), step.only_if):
                    break
                if step.starts_level:
                    started.append(len(clock.plays))
                if step.send:
                    live(step, step.send)
                if not sent:
                    made.append(step.name)
                sent += 1
                time.sleep(step.settle)
        except (RuntimeError, subprocess.TimeoutExpired) as error:
            stopped.append((step.name, step.wait, step.timeout, f"the screen could not be read: {error}"))
            return
    level = started[0] if started else scenario.level
    if level is not None and clock.wait_play(level + 1, scenario.seconds) is not None:
        live(scenarios.Step("the level's walk"), scenario.live_script())


def matched_at(scenario, sends, log_text):
    """The second of the run at which the game read the live script of the step that begins play (`begins_play`),
    or None when there is no such step or its script was not read: the game's log has a line `input: live at
    <second> s` for each live script, in the order they were written (`sends`). The second is the log line's own
    time (the run's clock, as `in play at` is), not the `<second>` in it: that one counts from when the title first
    reads its input, which was 14.6 s into a Black Ops III run on the Thor."""
    names = [step.name for step in scenario.steps if step.begins_play]
    if not names:
        return None
    seconds = [float(second) for second in re.findall(r"^\s*([\d.]+) \[\w\] input: live at [\d.]+ s", log_text, re.M)]
    for index, name in enumerate(sends):
        if name in names and index < len(seconds):
            return seconds[index]
    return None


def record_on_device(scenario, name, serial, arguments):
    """One scenario on one phone, recorded; returns what checks it (a call), or its report when it was not run."""
    out = Path(arguments.out) / name / scenario.name
    out.mkdir(parents=True, exist_ok=True)
    if scenario.blocked:
        say(f"SKIP  {name}/{scenario.name}: {scenario.blocked}")
        return {"verdict": "SKIP", "findings": [], "reason": scenario.blocked}
    target = phone.Device(serial, arguments.suffix)
    if scenario.prepared:
        # An app set up by hand: its game folder is where its own preferences say, and it is not installed here.
        if not target.has(f"{target.external(scenario.game)}/game/default.xex"):
            say(f"SKIP  {name}/{scenario.name}: {target.package(scenario.game)} is not set up on this phone")
            return {"verdict": "SKIP", "findings": [], "reason": "the app is not set up on this phone"}
        if scenario.needs_pack and scenario.needs_pack not in target.package_titles(scenario.game):
            say(f"SKIP  {name}/{scenario.name}: {target.package(scenario.game)} has no content package "
                f"“{scenario.needs_pack}”: the map is not in its menu")
            return {"verdict": "SKIP", "findings": [], "reason": f"no “{scenario.needs_pack}” package on this phone"}
    else:
        image = target.disc_image(scenario.game, scenarios.DISC_IMAGES[scenario.game])
        # The executables come from the folder a tester pushed (`scenarios.TEST_FILES`), never from the owner's
        # installed app unless the run is told to (`--owner-files`): the owner's apps and folders are not read.
        test_files = scenarios.TEST_FILES[scenario.game]
        files = target.owner_game(scenario.game) if arguments.owner_files else test_files
        if image is None:
            say(f"SKIP  {name}/{scenario.name}: the disc image of {scenario.game} is not on this phone")
            return {"verdict": "SKIP", "findings": [], "reason": "the game is not on this phone"}
        if not target.has(f"{files}/default.xex"):
            raise RuntimeError(
                f"{scenario.game} has no executables on this phone: push default.xex and default_mp.xex of "
                f"{scenario.game}/tu0 of a set-up checkout to {test_files} (adb push), or say --owner-files to copy "
                f"them from the owner's installed app")
    level, heat = target.battery()
    if level < arguments.battery_floor:
        raise SystemExit(f"{name}: battery at {level}%: charge it before a run")
    say(f"{name}/{scenario.name}: {scenario.what} ({scenario.seconds} s; battery {level}%, {heat:.0f} C)")
    try:
        if scenario.prepared:
            target.set_prefs(scenario.game, phone.RUN_PREFS)
        else:
            target.install(scenario.game, arguments.apks)
            # Advanced Warfare's install disc's packages lie beside its executables.
            target.provision(scenario.game, image, files, packages=not arguments.owner_files)
        switches = scenario.switches(f"{target.external(scenario.game)}/vqframes", arguments.dump_every)
        frame_log = f"{target.external(scenario.game)}/frames.csv"
        if arguments.frame_log is not None:
            switches["MW2_FRAME_LOG"] = frame_log
            if arguments.frame_log:
                switches["MW2_FRAME_LOG_SHADERS"] = arguments.frame_log
        switches.update(switch.split("=", 1) for switch in arguments.switch)
        if scenario.level is not None or scenario.steps:
            switches["MW2_INPUT_LIVE"] = f"{target.external(scenario.game)}/{phone.LIVE}"
        clock = target.start(scenario.game, scenario.title, switches)
        stopped, made, started, sends = [], [], [], []
        if scenario.level is not None or scenario.steps:
            threading.Thread(target=drive, args=(scenario, target, clock, stopped, made, started, sends),
                             daemon=True).start()
        try:
            # The menus before play are not recorded: three minutes of a segment are better spent on the level.
            record_from = max(0.0, scenario.play_from - arguments.lead)
            time.sleep(max(0.0, record_from - 4.0))
            segments = target.record(scenario.seconds - record_from + 2, out, "recording")
            deadline = time.monotonic() + 45
            while target.running(scenario.game) and time.monotonic() < deadline:
                time.sleep(2)
        finally:
            clock.close()
        target.stop(scenario.game)
        log_file = target.pull_log(scenario.game, out / "game.log")
        dumps = target.pull_dumps(scenario.game, out / "frames") if arguments.dump_every else None
        if arguments.frame_log is not None:
            target.adb("pull", frame_log, str(out / "frames.csv"), check=True)
    finally:
        if not arguments.keep and not scenario.prepared:
            target.remove(scenario.game)
    nought = clock.nought()
    if nought is None:
        raise RuntimeError("no line of the phone's log named a second of the run: the recording cannot be placed in it")

    def check():
        log = gamelog.read(log_file)
        judged = dataclasses.replace(scenario, level=started[0]) if started else scenario
        play_from = judged.judged_from(log)
        # The play window of a scenario whose menus are steps begins when the game read the live script of the
        # step that begins play ("in the match": the walk), not at the clock's guess: a slow phone's menu seconds
        # are never measured as play.
        begun = matched_at(scenario, sends, Path(log_file).read_text(encoding="utf-8", errors="replace"))
        if begun is not None:
            play_from = max(play_from, begun)
        report = examine([(path, began - nought) for path, began in segments], out, log=log,
                         dumps=dumps, mask="hud", combat_from=judged.combat_at(log),
                         play_from=play_from, expect_driver=arguments.driver,
                         over_at=judged.over_at(log), rain=judged.rain, view_jumps=judged.view_jumps,
                         levels=0 if judged.level is None else judged.level + 1, stopped=stopped,
                         block_wall=judged.block_wall)
        if scenario.steps:
            (out / "steps.txt").write_text("\n".join(made) + "\n", encoding="utf-8")
        write_report(report, out, f"{name}/{scenario.name}")
        return report

    return check


def command_suite(arguments, chosen=None):
    # A part of the suite, for a slot that has no room for all of it.
    chosen = chosen or [scenarios.named(name) for name in arguments.scenarios] or scenarios.SUITE
    devices = arguments.device or list(scenarios.DEVICES)
    reports = {}
    # A recording is checked while the next scenario plays: the phone's slot
    # is short and the checking needs nothing of the phone.
    with ThreadPoolExecutor(max_workers=1) as checking:
        for name in devices:
            if name not in scenarios.DEVICES:
                raise SystemExit(f"no device {name}: one of {', '.join(scenarios.DEVICES)}")
            lock = phone.DeviceLock(arguments.lock_dir, name, arguments.owner, "visualqa suite")
            with lock.held(say):
                for scenario in chosen:
                    # Install, the run, the pull and the removal, before the slot is over.
                    lock.room_for(scenario.seconds + 150, say=say)
                    try:
                        recorded = record_on_device(scenario, name, scenarios.DEVICES[name], arguments)
                    except (RuntimeError, subprocess.TimeoutExpired) as error:
                        say(f"FAIL  {name}/{scenario.name}: {error}")
                        recorded = {"verdict": "FAIL", "findings": [], "reason": str(error)}
                    reports[f"{name}/{scenario.name}"] = checking.submit(recorded) if callable(recorded) else recorded
        # Whoever holds the phones for this run can let them go: what is left needs none.
        say("the phones are done with; checking the recordings")
        reports = {name: report if isinstance(report, dict) else report.result() for name, report in reports.items()}
    summary = Path(arguments.out) / f"suite_{'_'.join(devices)}.json"
    summary.write_text(json.dumps(reports, indent=1), encoding="utf-8")
    say("")
    for name, report in reports.items():
        faults = sorted({finding["check"] for finding in report["findings"] if finding["severity"] == detectors.FAIL})
        say(f"{report['verdict']:4s}  {name}  {', '.join(faults) or report.get('reason', '')}")
    failed = [name for name, report in reports.items() if report["verdict"] == "FAIL"]
    say(f"{len(reports) - len(failed)} of {len(reports)} runs without a failure; reports in {arguments.out}")
    return 1 if failed else 0


def command_run(arguments):
    return command_suite(arguments, [scenarios.named(arguments.scenario)])


# ---- a Windows build


def command_windows(arguments):
    """Runs a Windows build through a scenario and checks the frames it writes itself."""
    scenario = scenarios.named(arguments.scenario)
    out = Path(arguments.out).resolve() / "windows" / scenario.name
    dumped = out / "frames"
    dumped.mkdir(parents=True, exist_ok=True)
    for old in dumped.iterdir():
        old.unlink()
    log_file = out / "game.log"
    environment = dict(os.environ)
    environment.update(scenario.switches(str(dumped), arguments.dump_every))
    environment["MW2_LOG_FILE"] = str(log_file)
    # Each line with its time: the frames are placed in the run by the lines that say they were written.
    environment["MW2_LOG_TIME"] = "1"
    if not arguments.game:
        raise SystemExit("give the game's command after --: build-win\\mw2.exe mw2\\default.pe mw2\\game")
    say(f"windows/{scenario.name}: {scenario.what} ({scenario.seconds} s)")
    subprocess.run(arguments.game, env=environment, cwd=arguments.cwd, timeout=scenario.seconds + 180, check=False)
    log = gamelog.read(log_file) if log_file.is_file() else None
    # The frames are the recording here: a tenth of a second apart, so a
    # flash of one frame is seen one time in six and a patch only in a view
    # that stands, but what is seen is exact.
    report = examine([(dumped, 0.0)], out, log=log, mask="hud", play_from=scenario.play_from,
                     combat_from=scenario.combat_from, over_at=scenario.over_at(log), block_wall=scenario.block_wall)
    write_report(report, out, f"windows/{scenario.name}")
    # A thousand frames are gigabytes; the pictures of the faults are kept.
    shutil.rmtree(dumped)
    return 1 if report["verdict"] == "FAIL" else 0


# ---- recordings already made


def command_analyse(arguments):
    failed = False
    for source in arguments.source:
        source = Path(source)
        out = Path(arguments.out) / "analyse" / source.stem
        log = gamelog.read(arguments.log) if arguments.log else None
        # A recording made by hand has menus and fights in it, and without a
        # log that has a line a second nothing says where: its single-frame
        # patches are then remarked on, unless it is said to be calm play.
        placed = arguments.play or arguments.menu or (log is not None and bool(log.seconds))
        report = examine([(source, arguments.offset)], out, log=log, mask=arguments.mask,
                         assume_play=not arguments.menu, combat_from=None if placed else 0.0,
                         expect_driver=arguments.driver if log else None, by_hand=True)
        write_report(report, out, str(source))
        failed |= report["verdict"] == "FAIL"
    return 1 if failed else 0


def command_calibrate(arguments):
    """Runs the checks over the labelled set and prints which recordings they got right."""
    manifest = json.loads(Path(arguments.manifest).read_text(encoding="utf-8"))
    root = Path(arguments.root)
    counts = {"caught": 0, "missed": 0, "passed": 0, "false alarm": 0}
    absent = 0
    thresholds = detectors.Thresholds()
    for entry in manifest["recordings"]:
        source = root / entry["file"]
        if not source.exists():
            absent += 1
            say(f"  absent       {entry['file']}")
            continue
        cache = Path(arguments.out) / "calibrate" / (entry["file"].replace("/", "_") + f".{entry.get('mask', 'hud')}.npz")
        log = gamelog.read(root / entry["log"]) if entry.get("log") else None
        m = measured(source, entry.get("mask", "hud"), cache)
        play_from = entry.get("play_from", 0.0)
        context = detectors.Context(log=log, assume_play=not entry.get("menu", False), offset=entry.get("offset", 0.0),
                                    combat_from=entry.get("combat_from"),
                                    exempt=((0.0, play_from),) if play_from else (),
                                    block_wall=entry.get("block_wall", False))
        if source.is_file() and source.suffix.lower() in (".png", ".jpg"):
            # One picture cannot show a fault lasting several frames: that the check sees it is its pass.
            failures = sorted({finding.check for finding in detectors.blocks(m, context, thresholds)})
        else:
            found = detectors.from_pictures(m, context, thresholds)
            failures = sorted({finding.check for finding in found if finding.severity == detectors.FAIL})
        wanted = entry.get("faults", [])
        if wanted:
            outcome = "caught" if set(wanted) & set(failures) else "missed"
        else:
            outcome = "false alarm" if failures else "passed"
        counts[outcome] += 1
        say(f"  {outcome:12s} {entry['file']}: labelled {', '.join(wanted) or 'clean'}; found {', '.join(failures) or 'nothing'}")
    bad = counts["caught"] + counts["missed"]
    flagged = counts["caught"] + counts["false alarm"]
    say(f"{counts['caught']} of {bad} faulty recordings caught, {counts['passed']} of "
        f"{counts['passed'] + counts['false alarm']} clean ones passed"
        + (f", {absent} not found under {root}" if absent else ""))
    say(f"recall {counts['caught'] / bad:.2f}, precision {counts['caught'] / flagged:.2f}" if bad and flagged else
        "no recall or precision: no faulty recording was found")
    return 1 if counts["missed"] or counts["false alarm"] else 0


def command_list(arguments):
    for scenario in scenarios.SUITE:
        say(f"{scenario.name:14s} {scenario.seconds:4d} s  {scenario.what}")
    return 0


def main():
    here = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", default=os.environ.get("VISUALQA_OUT", "visualqa-out"),
                        help="where reports, recordings and pictures go (never inside the repository's tracked files)")
    commands = parser.add_subparsers(dest="command", required=True)

    def device_options(command):
        command.add_argument("--device", action="append", help="thor or flip; both when not given")
        command.add_argument("--apks", default=os.environ.get("VISUALQA_APKS", "."),
                             help="the folder of <game>.vq.apk and <game>-game.vq.apk")
        command.add_argument("--suffix", default=".vq", help="the test app's package suffix")
        command.add_argument("--serial", action="append", default=[], metavar="NAME=SERIAL",
                             help="the adb serial of a phone that is on Wi-Fi, as the lock folder's devices.txt "
                                  "names it (the third column), where the USB serial of `scenarios.DEVICES` is not")
        command.add_argument("--lock-dir", default=os.environ.get("VISUALQA_LOCK_DIR"),
                             help="the folder of device locks; a run without one must say --no-lock")
        command.add_argument("--no-lock", action="store_true", help="the phone is nobody else's")
        command.add_argument("--owner", default=os.environ.get("VISUALQA_OWNER", os.environ.get("USERNAME", "visualqa")),
                             help="the name written into the lock")
        command.add_argument("--owner-files", action="store_true",
                             help="copy the game's executables from the owner's installed app instead of the folder "
                                  "pushed to /sdcard/Download/visualqa-<game> (scenarios.TEST_FILES): the owner's "
                                  "apps are read only when this is said")
        command.add_argument("--driver", choices=("bundled", "system"), default="bundled",
                             help="the Vulkan driver a run must have used: a run on another one fails")
        command.add_argument("--dump-every", type=int, default=240,
                             help="the game writes every so many of its frames itself as well (0: none)")
        command.add_argument("--bit-rate", type=int, default=None,
                             help="the recording's bits a second (device.BIT_RATE, 12 million): a phone with no room "
                                  "for 250 MB of recording says less and sees a flash less well")
        command.add_argument("--lead", type=float, default=12.0, help="seconds recorded before play")
        command.add_argument("--battery-floor", type=int, default=20)
        command.add_argument("--keep", action="store_true", help="leave the test app on the phone after the run")
        command.add_argument("--frame-log", nargs="?", const="", metavar="HASHES",
                             help="the renderer's line a frame (MW2_FRAME_LOG) is kept as frames.csv; with pixel "
                                  "shader hashes, comma-separated, their draws are counted in it (MW2_FRAME_LOG_SHADERS)")
        command.add_argument("--switch", action="append", default=[], metavar="NAME=VALUE",
                             help="one more switch for the run (docs/switches.md)")

    suite = commands.add_parser("suite", help="every standard scenario, or the ones named")
    suite.add_argument("scenarios", nargs="*", help="a part of the suite; all of it when none is named")
    device_options(suite)
    run = commands.add_parser("run", help="one scenario")
    run.add_argument("scenario")
    device_options(run)
    windows = commands.add_parser("windows", help="one scenario on a Windows build")
    windows.add_argument("scenario")
    windows.add_argument("--cwd", default=".")
    # Every frame's picture would be exact and the run a slide show; one in
    # six keeps a flash of one frame visible in one run of six.
    windows.add_argument("--dump-every", type=int, default=6, help="the game writes every so many of its frames")
    windows.add_argument("game", nargs="*", help="after --: the game's command")
    analyse = commands.add_parser("analyse", help="recordings already made")
    analyse.add_argument("source", nargs="+")
    analyse.add_argument("--log")
    analyse.add_argument("--offset", type=float, default=0.0, help="seconds of the run at the recording's first frame")
    analyse.add_argument("--mask", choices=sorted(frames.MASKS), default="touch")
    analyse.add_argument("--menu", action="store_true", help="the recording is of menus: the play-only checks are left out")
    analyse.add_argument("--play", action="store_true",
                         help="the recording is of calm play throughout: a patch that differs for one frame is a fault")
    analyse.add_argument("--driver", choices=("bundled", "system"), default=None)
    calibrate = commands.add_parser("calibrate", help="precision and recall on the labelled set")
    calibrate.add_argument("manifest", nargs="?", default=str(here / "calibration.json"))
    calibrate.add_argument("--root", default=os.environ.get("VISUALQA_CALIBRATION", "."))
    commands.add_parser("list", help="the scenarios")

    # `--suite` reads as the flag the release notes name it by.
    argv = ["suite" if argument == "--suite" else argument for argument in sys.argv[1:]]
    arguments = parser.parse_args(argv)
    if getattr(arguments, "bit_rate", None):
        phone.BIT_RATE = arguments.bit_rate
    for given in getattr(arguments, "serial", []):
        name, _, serial = given.partition("=")
        scenarios.DEVICES[name] = serial
    if arguments.command in ("suite", "run") and not arguments.lock_dir and not arguments.no_lock:
        raise SystemExit("name the folder of device locks (--lock-dir or VISUALQA_LOCK_DIR), or say --no-lock")
    handler = {"suite": command_suite, "run": command_run, "windows": command_windows, "analyse": command_analyse,
               "calibrate": command_calibrate, "list": command_list}[arguments.command]
    return handler(arguments)


if __name__ == "__main__":
    sys.exit(main())
