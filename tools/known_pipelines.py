#!/usr/bin/env python3
"""known_pipelines.py <out.inc> [--note <text>]... <game.log or list.inc> [<game.log or list.inc> ...]

Writes the list of pipelines a title's levels are known to be drawn with
(runtime/gpu/vulkan/known_pipelines.h) from the logs of runs of them: every
pipeline the runs built (the log's `renderer: building pipeline` lines), in
the order the first log came to them, then what each later log adds. A line
is the names of two of the title's programs (hashes of their microcode, as
the renderer names them) and the state they were drawn with; nothing of the
title's own is read or written. A source that ends in `.inc` is a list
written before (the output's own name too: it is read before it is written),
so the logs of later runs add to a list whose logs are gone. `--note` puts a
line into the list's heading -- which runs these were, of which build -- and
a list written before keeps the notes it has.

A pipeline no source built while the sun cast no shadows is marked
`vk::known::kShadowsOnly`: a log says when they go and come
(`shadows: the sun casts none (sm_enable 0)` / `... them again (sm_enable 1)`),
and the app's graphics line or MW2_SHADOWS says how a run began; a log that
says nothing of them (Black Ops III, whose shadows are the title's) marks
nothing. The runtime builds such an entry only where the shadows may come on.

The runs have to be ones of the renderer the list is for, with the app's
defaults, on devices of whole pipelines and dynamic rendering (the K56's Mali,
an Adreno under Turnip), and first visits on a fresh install: a start that
rebuilt a previous run's recorded pipelines (`renderer: prewarming`) names
every level that install ever drew, and is refused. Another renderer, or
another device's formats, names pipelines no draw of this one asks for, which
are then compiled for nothing.

    python tools/known_pipelines.py runtime/gpu/vulkan/known_bo1.inc <run>/game.log <another run>/game.log
    python tools/known_pipelines.py runtime/gpu/vulkan/known_bo1.inc runtime/gpu/vulkan/known_bo1.inc <a later run>/game.log
"""
import re
import sys

BUILT = re.compile(r"renderer: building pipeline ([0-9A-F]{16})/([0-9A-F]{16}) \(c=(\d+), d=(\d+), topo=(\d+), s=(\d+), "
                   r"blend=([0-9A-F]{8}), mask=([0-9A-F]+), depth=([0-9A-F]{8}), mode=([0-9A-F]{8})")
DEVICE = re.compile(r"\[i\] device: (.*?); fallbacks")
SHADOWLESS = "shadows: the sun casts none (sm_enable 0)"
SHADOWED = "shadows: the sun casts them again (sm_enable 1)"
# How a run's shadows began: the app's graphics line, or the switch as the app or options.txt set it.
CHOSEN = re.compile(r"app: graphics: .*sun shadows (on|off) \(chosen\)|android: MW2_SHADOWS=([01])\b")
PREWARMED = "renderer: prewarming "
SHADOWS_ONLY = "vk::known::kShadowsOnly"
LISTED = re.compile(r"\{ 0x([0-9A-F]{16})ull, 0x([0-9A-F]{16})ull, (\d+), (\d+), (\d+), 0x([0-9A-F]{8}), 0x([0-9A-F]+), (\d+)"
                    r"(, " + re.escape(SHADOWS_ONLY) + r")? \},")
LISTED_ON = re.compile(r"// Built on: (.*)")
NOTED = re.compile(r"// Note: (.*)")


def read(path):
    """The pipelines a log (or a list written before) names, in its order, the devices it says it ran on, and those of
    its pipelines it built only while the sun cast shadows (or a list marks so)."""
    if path.endswith(".inc"):
        keys, _ = read_list(path)
        return keys, devices_of(path), shadows_of(path)
    keys, device = [], None
    seen, shadowed = set(), set()
    # None: the log has not said, which marks nothing.
    shadows = None
    with open(path, encoding="utf-8", errors="replace") as log:
        for line in log:
            if device is None:
                said = DEVICE.search(line)
                if said:
                    device = said.group(1)
            if PREWARMED in line:
                raise SystemExit(f"{path}: a start that rebuilt a previous run's recorded pipelines (renderer: prewarming):"
                                 " it names every level the install ever drew; give first visits on a fresh install")
            if SHADOWLESS in line:
                shadows = False
            elif SHADOWED in line:
                shadows = True
            elif shadows is None:
                chosen = CHOSEN.search(line)
                if chosen:
                    shadows = chosen.group(1) == "on" or chosen.group(2) == "1"
            built = BUILT.search(line)
            if not built:
                continue
            vertex, pixel, colour, depth, topology, samples, blend, mask, depth_control, mode = built.groups()
            # A device of render passes keys a pipeline by the depth and mode registers too: not a list for this.
            if int(depth_control, 16) or int(mode, 16):
                raise SystemExit(f"{path}: a pipeline keyed by the depth control or the mode: not a device of dynamic rendering")
            key = (vertex, pixel, int(colour), int(depth), int(topology), blend, int(mask, 16) & 0xF, int(samples))
            if key not in seen:
                seen.add(key)
                keys.append(key)
                if shadows:
                    shadowed.add(key)
    return keys, [device] if device else [], shadowed


def read_list(path):
    keys, device = [], None
    with open(path, encoding="utf-8") as file:
        for line in file:
            on = LISTED_ON.match(line)
            if on and device is None:
                device = on.group(1).strip()
            listed = LISTED.match(line)
            if listed:
                vertex, pixel, colour, depth, topology, blend, mask, samples, _ = listed.groups()
                keys.append((vertex, pixel, int(colour), int(depth), int(topology), blend, int(mask, 16), int(samples)))
    return keys, device


def devices_of(path):
    """Every device a list written before says its runs were on."""
    with open(path, encoding="utf-8") as file:
        return [on.group(1).strip() for on in map(LISTED_ON.match, file) if on]


def shadows_of(path):
    """The pipelines a list written before marks as drawn only with the sun's shadows on."""
    marked = set()
    with open(path, encoding="utf-8") as file:
        for listed in map(LISTED.match, file):
            if listed and listed.group(9):
                vertex, pixel, colour, depth, topology, blend, mask, samples, _ = listed.groups()
                marked.add((vertex, pixel, int(colour), int(depth), int(topology), blend, int(mask, 16), int(samples)))
    return marked


def notes_of(path):
    """The notes a list written before has in its heading."""
    with open(path, encoding="utf-8") as file:
        return [noted.group(1).strip() for noted in map(NOTED.match, file) if noted]


def main(arguments):
    notes = []
    while "--note" in arguments:
        at = arguments.index("--note")
        if at + 1 >= len(arguments):
            raise SystemExit(__doc__)
        notes.append(arguments[at + 1])
        del arguments[at:at + 2]
    if len(arguments) < 2:
        raise SystemExit(__doc__)
    out, logs = arguments[0], arguments[1:]
    listed, seen, devices, counts, kept = [], set(), [], [], []
    # The pipelines some source built while the sun cast no shadows (or did not say).
    shadowless = set()
    for path in logs:
        keys, said, shadowed = read(path)
        if path.endswith(".inc"):
            kept += [note for note in notes_of(path) if note not in kept]
        devices += [device for device in said if device not in devices]
        added = 0
        for key in keys:
            if key not in shadowed:
                shadowless.add(key)
            if key not in seen:
                seen.add(key)
                listed.append(key)
                added += 1
        counts.append((len(keys), added))
    notes = kept + [note for note in notes if note not in kept]
    runs = sum(1 for path in logs if not path.endswith(".inc"))
    lists = len(logs) - runs
    marked = sum(1 for key in listed if key not in shadowless)
    with open(out, "w", encoding="utf-8", newline="\n") as file:
        file.write("// Written by tools/known_pipelines.py from %sthe logs of %d run(s): %d pipelines (%s).\n"
                   % ("%d list(s) written before and " % lists if lists else "", runs, len(listed),
                      "; ".join("%d, %d of them new" % count for count in counts)))
        if marked:
            file.write("// Drawn only with the sun's shadows on (%s): %d of them.\n" % (SHADOWS_ONLY, marked))
        for note in notes:
            file.write("// Note: %s\n" % note)
        for device in devices:
            file.write("// Built on: %s\n" % device)
        file.write("// vertex program, pixel program, colour format, depth format, topology, blend control, colour mask, samples\n")
        for key in listed:
            vertex, pixel, colour, depth, topology, blend, mask, samples = key
            file.write("{ 0x%sull, 0x%sull, %d, %d, %d, 0x%s, 0x%X, %d%s },\n"
                       % (vertex, pixel, colour, depth, topology, blend, mask, samples,
                          "" if key in shadowless else ", " + SHADOWS_ONLY))
    print("%s: %d pipelines from %d source(s), %d of them drawn only with the sun's shadows on"
          % (out, len(listed), len(logs), marked))


if __name__ == "__main__":
    main(sys.argv[1:])
