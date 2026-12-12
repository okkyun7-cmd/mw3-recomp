"""The tool that writes the lists of known pipelines (tools/known_pipelines.py; runtime/gpu/vulkan/known_pipelines.h).

On logs made up here: a list holds every pipeline the logs built, once, in the order the logs came to them; a list
written before is added to and keeps its notes, its devices and its marks; the devices the runs were on are in the
heading; a pipeline no run built while the sun cast no shadows is marked as drawn only with them; a log of a device
that keys its pipelines by more than a list holds (render passes: the depth control and the mode) is refused, since a
list of it would name pipelines that are not the ones its draws ask for, and so is a log of a start that rebuilt a
previous run's recorded pipelines, which names every level that install drew. Nothing of a title is read: the logs'
lines are two program names and numbers of state."""
import importlib.util
import io
import os
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("known_pipelines", ROOT / "tools/known_pipelines.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)

DEVICE = "Arm Mali (Mali-G57, vendor 13B5 device 90910010), driver Mali-G57 v1.r41p0 (41.0.0), Vulkan 1.3.225"
ADRENO = "Qualcomm Adreno (Turnip Adreno (TM) 650, vendor 5143 device 06050002), driver Turnip Mesa 27.0.0-devel, Vulkan 1.3.367"
SHADOWLESS = ("    0.348 [i] shadows: the sun casts none (sm_enable 0): no window of play has shown the room for them yet, or the"
              " last one with them came late; MW2_SHADOWS=1 keeps them\n")
SHADOWED = "   86.887 [i] shadows: the sun casts them again (sm_enable 1)\n"


def built(vertex, pixel, colour=37, depth=129, topology=3, samples=1, blend="00010001", mask="F",
          depth_control="00000000", mode="00000000"):
    return (f"    1.579 [i] renderer: building pipeline {vertex}/{pixel} (c={colour}, d={depth}, topo={topology}, "
            f"s={samples}, blend={blend}, mask={mask}, depth={depth_control}, mode={mode}, pass=0x0)...\n")


A = ("6F396A6C4CEA6FEF", "3C84454EDE2D3281")
B = ("6FF925AF38A19A76", "D0C7E9595FC160B9")
C = ("593ACC2A2026FA0C", "6586C965749E76FC")


class KnownPipelinesTool(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)

    def path(self, name):
        return os.path.join(self.folder.name, name)

    def log(self, name, lines, device=DEVICE):
        with open(self.path(name), "w", encoding="utf-8") as file:
            file.write("    0.100 [i] something else\n")
            if device:
                file.write(f"    1.275 [i] device: {device}; fallbacks: BC textures decoded in software\n")
            file.writelines(lines)
        return self.path(name)

    def run_tool(self, *arguments):
        with unittest.mock.patch("sys.stdout", new=io.StringIO()):
            tool.main(list(arguments))

    def test_a_list_is_every_pipeline_once_in_the_logs_order(self):
        first = self.log("first.log", [built(*A), built(*B), built(*A)])
        second = self.log("second.log", [built(*B), built(*C, blend="010B0706"), built(*C, blend="010B0706", mask="0")])
        out = self.path("known.inc")
        self.run_tool(out, first, second)
        keys, device = tool.read_list(out)
        self.assertEqual(device, DEVICE)
        self.assertEqual(keys, [
            (A[0], A[1], 37, 129, 3, "00010001", 0xF, 1),
            (B[0], B[1], 37, 129, 3, "00010001", 0xF, 1),
            (C[0], C[1], 37, 129, 3, "010B0706", 0xF, 1),
            (C[0], C[1], 37, 129, 3, "010B0706", 0x0, 1),
        ])
        text = Path(out).read_text(encoding="utf-8")
        self.assertIn("from the logs of 2 run(s): 4 pipelines (2, 2 of them new; 3, 2 of them new)", text)
        # What the C++ includes: one aggregate a line, nothing else but comments.
        for line in text.splitlines():
            self.assertTrue(line.startswith("// ") or tool.LISTED.fullmatch(line), line)

    def test_a_list_written_before_is_added_to_and_keeps_its_notes(self):
        out = self.path("known.inc")
        self.run_tool(out, "--note", "the first runs", self.log("first.log", [built(*A)]))
        self.run_tool(out, "--note", "a later run", out, self.log("later.log", [built(*A), built(*B)]))
        keys, _ = tool.read_list(out)
        self.assertEqual([key[:2] for key in keys], [A, B])
        self.assertEqual(tool.notes_of(out), ["the first runs", "a later run"])
        self.assertIn("from 1 list(s) written before and the logs of 1 run(s): 2 pipelines", Path(out).read_text("utf-8"))
        # The same note twice is one note.
        self.run_tool(out, "--note", "a later run", out)
        self.assertEqual(tool.notes_of(out), ["the first runs", "a later run"])

    def test_only_one_target_of_the_colour_mask_is_kept(self):
        out = self.path("known.inc")
        self.run_tool(out, self.log("wide.log", [built(*A, mask="FF")]))
        self.assertEqual(tool.read_list(out)[0][0][6], 0xF)

    def test_a_device_of_render_passes_is_refused(self):
        for field in ("depth_control", "mode"):
            log = self.log(field + ".log", [built(*A, **{field: "00000070"})])
            with self.assertRaises(SystemExit) as refused:
                self.run_tool(self.path("known.inc"), log)
            self.assertIn("not a device of dynamic rendering", str(refused.exception))

    def test_a_log_that_built_nothing_gives_an_empty_list_and_says_so(self):
        out = self.path("known.inc")
        self.run_tool(out, self.log("nothing.log", []))
        self.assertEqual(tool.read_list(out)[0], [])
        self.assertIn(": 0 pipelines", Path(out).read_text("utf-8"))

    def test_a_pipeline_drawn_only_with_the_shadows_on_is_marked(self):
        # The Flip's run: A before the shadows came on, B and C after; the Thor's: C with them off.
        flip = self.log("flip.log", [SHADOWLESS, built(*A), SHADOWED, built(*B), built(*C)], device=ADRENO)
        thor = self.log("thor.log", [SHADOWLESS, built(*C)])
        out = self.path("known.inc")
        self.run_tool(out, flip, thor)
        self.assertEqual([key[:2] for key in tool.read_list(out)[0]], [A, B, C])
        self.assertEqual({key[:2] for key in tool.shadows_of(out)}, {B})
        text = Path(out).read_text(encoding="utf-8")
        self.assertIn("// Drawn only with the sun's shadows on (vk::known::kShadowsOnly): 1 of them.", text)
        self.assertIn("0xF, 1, vk::known::kShadowsOnly },", text)
        for line in text.splitlines():
            self.assertTrue(line.startswith("// ") or tool.LISTED.fullmatch(line), line)
        # Read back and added to, the mark stays where no run drew the pipeline without the shadows, and goes where
        # a later one does.
        self.run_tool(out, out)
        self.assertEqual({key[:2] for key in tool.shadows_of(out)}, {B})
        self.run_tool(out, out, self.log("later.log", [SHADOWLESS, built(*B)]))
        self.assertEqual(tool.shadows_of(out), set())

    def test_a_log_that_says_nothing_of_the_shadows_marks_nothing(self):
        # Black Ops III's: its shadows are the title's, and no line says when they go or come.
        out = self.path("known.inc")
        self.run_tool(out, self.log("bo3.log", [built(*A), built(*B)]))
        self.assertEqual(tool.shadows_of(out), set())
        self.assertNotIn("kShadowsOnly", Path(out).read_text(encoding="utf-8"))

    def test_a_run_begun_with_the_shadows_chosen_on_marks_what_it_built_alone(self):
        chosen = "    0.022 [i] app: graphics: FPS limit 60, sun shadows on (chosen), field of view 85\n"
        out = self.path("known.inc")
        self.run_tool(out, self.log("on.log", [chosen, built(*A), built(*B)]), self.log("off.log", [SHADOWLESS, built(*A)]))
        self.assertEqual({key[:2] for key in tool.shadows_of(out)}, {B})

    def test_a_start_from_recorded_pipelines_is_refused(self):
        log = self.log("warm.log", ["    0.415 [i] renderer: prewarming 287 recorded pipelines\n", built(*A)])
        with self.assertRaises(SystemExit) as refused:
            self.run_tool(self.path("known.inc"), log)
        self.assertIn("fresh install", str(refused.exception))

    def test_every_device_is_kept(self):
        out = self.path("known.inc")
        self.run_tool(out, self.log("k56.log", [built(*A)]), self.log("flip.log", [built(*B)], device=ADRENO))
        self.run_tool(out, out, self.log("again.log", [built(*C)]))
        self.assertEqual(tool.devices_of(out), [DEVICE, ADRENO])
        self.assertEqual(tool.read_list(out)[1], DEVICE)

    def test_the_lists_the_app_carries_are_this_tools(self):
        # Each list in the tree reads back whole: as many pipelines as its heading says, as many marked as it says, the
        # K56's device first (its runs are a list's first), a note.
        lists = sorted((ROOT / "runtime/gpu/vulkan").glob("known_*.inc"))
        self.assertEqual([path.name for path in lists],
                         ["known_aw.inc", "known_bo1.inc", "known_bo1mp.inc", "known_bo3zm.inc", "known_cod4.inc",
                          "known_cod4mp.inc", "known_mw3.inc", "known_mw3mp.inc"])
        for path in lists:
            keys, device = tool.read_list(str(path))
            text = path.read_text(encoding="utf-8")
            said = int(text.split(" pipelines (")[0].rsplit(" ", 1)[1])
            self.assertEqual(len(keys), said, path.name)
            self.assertEqual(len(keys), len(set(keys)), path.name)
            marked = tool.shadows_of(str(path))
            self.assertTrue(marked <= set(keys), path.name)
            if marked:
                self.assertIn(": %d of them.\n" % len(marked), text, path.name)
            self.assertEqual(text.count("kShadowsOnly },"), len(marked), path.name)
            self.assertTrue(device and device.startswith("Arm Mali"), path.name)
            self.assertTrue(tool.notes_of(str(path)), path.name)


if __name__ == "__main__":
    unittest.main()
