"""The Korean answer's language guard (src/program/serve/lang_guard.hpp) in a reply's timings: BDONE's last field (the
guard's mode and counts) read into `last`, and the timings made of it."""
from __future__ import annotations

import types
import unittest

from serve.engine.process import ProcessEngine
from serve.service_core import request_timings

BDONE = "BDONE 0 400 stop 455.9 304 409 51 0 0 0 0"


def engine():
    eng = types.SimpleNamespace()
    eng.last = {"prompt_ms": 14.2, "reused": 0, "generated": 400}
    return eng


class LangGuardFields(unittest.TestCase):
    def test_counts(self):
        eng = engine()
        ProcessEngine._bdone_last(eng, (BDONE + " 2:11:0:1:2:0:3:5:1:4").split())
        self.assertEqual(eng.last["lang"], [2, 11, 0, 1, 2, 0, 3, 5, 1, 4])
        t = request_timings(13385, 400, eng.last)
        self.assertEqual((t["lang_mode"], t["lang_redraws"], t["lang_kept"], t["lang_other"], t["lang_glued"],
                          t["lang_broken"], t["lang_repicked"], t["lang_loops"], t["lang_loop_ends"], t["lang_in_args"]),
                         ("strict", 11, 0, 1, 2, 0, 3, 5, 1, 4))

    def test_off_and_absent(self):
        eng = engine()
        ProcessEngine._bdone_last(eng, (BDONE + " 0").split())   # a request without the guard
        self.assertEqual(request_timings(13385, 400, eng.last)["lang_mode"], "off")
        ProcessEngine._bdone_last(eng, BDONE.split())             # an engine without the field
        self.assertNotIn("lang", eng.last)
        self.assertNotIn("lang_mode", request_timings(13385, 400, eng.last))


if __name__ == "__main__":
    unittest.main()
