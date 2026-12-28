#!/usr/bin/env python3
"""Checks of the exception check (tools/check_no_exceptions.py).

No compiler is run: the output of objdump is written here, in the shape
the tools of the ESP32-C2 (copied from CI run 51429896111) and of the
ESP32 of the NM-TV-154 (CI run 52363843513) print. The check on the real
build runs in CI (.github/workflows/ci.yml).
Run: python3 tests/test_check_no_exceptions.py (needs loguru).
"""
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import check_no_exceptions as cne  # noqa: E402

GOOD = """
420337e2 <_ZnwjRKSt9nothrow_t>:
420337e2:\te111                \tbnez\ta0,420337e6 <_ZnwjRKSt9nothrow_t+0x4>
420337e4:\t4505                \tli\ta0,1
420337e6:\tfe356317          \tauipc\tt1,0xfe356
420337ea:\te9030067          \tjr\t-368(t1) # 40389676 <malloc>

420337ee <_ZnajRKSt9nothrow_t>:
420337ee:\te111                \tbnez\ta0,420337f2 <_ZnajRKSt9nothrow_t+0x4>
420337f6:\te8430067          \tjr\t-380(t1) # 40389676 <malloc>

420ec3a0 <_ZdlPv>:
420ec3a4:\t2d830067          \tjr\t728(t1) # 40389680 <free>

420ec3a8 <_ZdlPvj>:
420ec3a8:\tbfe5                \tj\t420ec3a0 <_ZdlPv>

40386000 <xQueueGenericSend>:
40386010:\t2a01                \tjal\t40386120 <__assert_func>

40386120 <__assert_func>:
40386140:\t3f65                \tjal\t40386100 <esp_system_abort>
"""
# The same functions of an ESP32: a far call loads the address first, and
# free() is shown with its second name.
ESP32 = """
4008e6ec g     F .iram0.text\t0000000c malloc
4008e70c g     F .iram0.text\t0000000a cfree
4008e70c g     F .iram0.text\t0000000a free

40088d00 <xQueueGenericSend>:
40088d75:\t059125        \tcall8\t4008e688 <__assert_func>

4008e688 <__assert_func>:
4008e68b:\tc8b881        \tl32r\ta8, 4008096c <_iram_text_start+0x568> (3ffb7450 <__stack_chk_guard>)
4008e6df:\tfa13a5        \tcall8\t40088818 <esp_system_abort>

40104810 <_ZnwjRKSt9nothrow_t>:
40104810:\t004136        \tentry\ta1, 32
40104818:\t363081        \tl32r\ta8, 400d20d8 <_stext+0x20b8> (4008e6ec <malloc>)
4010481b:\t0008e0        \tcallx8\ta8

40104824 <_ZnajRKSt9nothrow_t>:
4010482c:\t362b81        \tl32r\ta8, 400d20d8 <_stext+0x20b8> (4008e6ec <malloc>)
4010482f:\t0008e0        \tcallx8\ta8

401b34dc <_ZdlPv>:
401b34e2:\tec0681        \tl32r\ta8, 401ae4fc <hal_crypto_clr_key_entry+0xa0> (4008e70c <cfree>)
401b34e5:\t0008e0        \tcallx8\ta8

401b303c <_ZdaPv>:
401b3041:\t0049a5        \tcall8\t401b34dc <_ZdlPv>
"""
# The C++ library's own version: it goes through the ordinary new.
LIBRARY = GOOD.replace(
    "-368(t1) # 40389676 <malloc>", "-368(t1) # 420ec3ae <_Znwj>")


class ProgramTests(unittest.TestCase):
    """The sections and the functions of a program are judged."""

    def problems(self, disassembly):
        """Problems of the functions in `disassembly`."""
        functions = cne.jump_targets(disassembly)
        return (cne.memory_problems(functions)
                + cne.delete_problems(functions)
                + cne.check_problems(functions))

    def test_good_program_passes(self):
        self.assertEqual(self.problems(GOOD), [])

    def test_esp32_program(self):
        self.assertEqual(self.problems(ESP32), [])
        # The version of the library goes through the ordinary new.
        library = ESP32.replace("(4008e6ec <malloc>)", "(401b3064 <_Znwj>)")
        self.assertEqual(self.problems(library), [
            f"{name} goes to ['_Znwj'], expected only malloc"
            for name in cne.MEMORY_FUNCTIONS])

    def test_version_of_the_library_fails(self):
        problems = self.problems(LIBRARY)
        self.assertEqual(len(problems), 1)
        self.assertIn("_Znwj", problems[0])

    def test_missing_function_fails(self):
        # Both new, any delete and both steps of the library checks.
        self.assertEqual(len(self.problems("")), 5)

    def test_other_delete_fails(self):
        # The second delete goes through the first, so both are wrong.
        self.assertEqual(self.problems(GOOD.replace("<free>", "<other>")), [
            "_ZdlPv goes to ['other'], expected free",
            "_ZdlPvj goes to ['_ZdlPv'], expected free"])

    def test_other_array_delete_fails(self):
        problems = self.problems(
            GOOD + "\n420ec410 <_ZdaPvj>:\n420ec410:\tx\tj\t1 <other>\n")
        self.assertEqual(problems, [
            "_ZdaPvj goes to ['other'], expected free"])

    def test_deletes_in_a_circle_fail(self):
        # The array delete ends in free() through two others: fine.
        chain = {"_ZdlPv": ["free"], "_ZdlPvj": ["_ZdlPv"],
                 "_ZdaPvj": ["_ZdlPvj"]}
        self.assertEqual(cne.delete_problems(chain), [])
        # Two that only call each other never reach free().
        circle = {"_ZdlPv": ["free"], "_ZdaPv": ["_ZdaPvj"],
                  "_ZdaPvj": ["_ZdaPv"]}
        self.assertEqual(cne.delete_problems(circle), [
            "_ZdaPv goes to ['_ZdaPvj'], expected free",
            "_ZdaPvj goes to ['_ZdaPv'], expected free"])

    def test_missing_library_checks_fail(self):
        for step in cne.CHECK_PATH[1:]:
            with self.subTest(step=step):
                problems = self.problems(
                    GOOD.replace(f"\t40386120 <{step}>", "\t1 <other>")
                    .replace(f"\t40386100 <{step}>", "\t1 <other>"))
                self.assertEqual(len(problems), 1)
                self.assertIn(f"never calls {step}", problems[0])

    def test_second_name_of_free(self):
        table = ("40389680 g     F .iram0.text\t00000012 free\n"
                 "{} g     F .iram0.text\t00000012 cfree\n")
        code = GOOD.replace("<free>", "<cfree>")
        self.assertEqual(self.problems(table.format("40389680") + code), [])
        # The same name at another address is not free().
        self.assertEqual(
            len(self.problems(table.format("40389700") + code)), 2)

    def test_library_options(self):
        good = ("#define CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT 1\n"
                "#define CONFIG_COMPILER_OPTIMIZATION_ASSERTION_LEVEL 1\n")
        self.assertEqual(cne.option_problems(good), [])
        self.assertEqual(cne.option_problems(""), [
            "sdkconfig.h: CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT "
            "is off"])
        self.assertEqual(cne.option_problems(
            good + "#define CONFIG_COMPILER_CXX_EXCEPTIONS 1\n"),
            ["sdkconfig.h: CONFIG_COMPILER_CXX_EXCEPTIONS is on"])

    def test_aligned_nothrow_fails(self):
        name = "_ZnwjSt11align_val_tRKSt9nothrow_t"
        problems = self.problems(GOOD + f"\n420ec400 <{name}>:\n")
        self.assertEqual(problems, [
            f"{name} is not covered by src/NothrowNew.cpp"])

    def test_exception_tables_fail(self):
        self.assertEqual(cne.table_problems({".flash.text": 5}), [])
        self.assertEqual(len(cne.table_problems({".eh_frame": 92976})), 1)


if __name__ == "__main__":
    unittest.main()
