"""Exercise desktop command selection without configuring or building a second tree."""
from fnmatch import fnmatchcase
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import build as build_cli
import check
import package
import devtools
from devtools import ROOT, SCOPES


class ScopeTests(unittest.TestCase):
    def commands(self, *args):
        with patch.object(sys, "argv", ["check.py", "--preset", "windows-release", *args]), \
                patch.object(check, "tool", side_effect=str), patch.object(check, "run") as run, \
                patch.object(check, "verify_selection"), patch.object(check, "format_sources") as fmt, patch("builtins.print"):
            self.assertEqual(check.main(), 0)
            fmt.assert_not_called()
            return [call.args[0] for call in run.call_args_list]

    def test_default_is_engine_and_explicit_checks_do_not_use_all_build(self):
        for scope in ("engine", "bt", "dc", "active", "legacy"):
            with self.subTest(scope=scope):
                args = [] if scope == "engine" else ["--scope", scope]
                configure, build, test = self.commands(*args)
                self.assertIn("-DBIRCH_SCOPE=" + scope, configure)
                self.assertIn("-DBUILD_TESTING=ON", configure)
                self.assertIn("-DBIRCH_GPU_TESTS=OFF", configure)
                self.assertEqual(build[-2:], ["--target", "birch_checks"])
                self.assertIn("--no-tests=error", test)
                self.assertEqual(test[test.index("-C") + 1], "Release")

    def test_build_only_never_selects_a_test_target(self):
        for scope in SCOPES:
            with self.subTest(scope=scope), patch.object(build_cli.platform, "system", return_value="Windows"), \
                    patch.object(sys, "argv", ["build.py", "--scope", scope]), \
                    patch.object(build_cli, "verify_selection"), patch.object(build_cli, "tool", side_effect=str), \
                    patch.object(build_cli, "run") as run:
                self.assertEqual(build_cli.main(), 0)
                configure, build = [call.args[0] for call in run.call_args_list]
                self.assertIn("-DBIRCH_SCOPE=" + scope, configure)
                self.assertIn("-DBUILD_TESTING=OFF", configure)
                self.assertEqual(build[-2:], ["--target", "birch_build"])

    def test_concurrent_scope_change_stops_before_ctest(self):
        with patch.object(sys, "argv", ["check.py", "--scope", "bt"]), \
                patch.object(check, "tool", side_effect=str), patch.object(check, "run") as run, \
                patch.object(devtools, "cache_values", return_value={"BIRCH_SCOPE": "dc"}):
            with self.assertRaisesRegex(RuntimeError, "selection changed"):
                check.main()
            self.assertEqual(run.call_count, 2)

    def test_ci_routes(self):
        # Exercise the ordered path lists shared by push and PR. These examples
        # only use names where a one-segment glob and ** are unambiguous.
        workflows = ROOT / ".github/workflows"
        selections = {}
        for name, filename in (("bt", "bittitan-main"), ("dc", "cavern-dedicated"), ("engine", "ci")):
            source = (workflows / (filename + ".yml")).read_text(encoding="utf-8")
            self.assertIn("paths: *inputs", source)
            paths = source.split("paths: &inputs", 1)[1].split("  pull_request:", 1)[0]
            selections[name] = [line.strip()[3:-1] for line in paths.splitlines() if line.strip()]
        legacy = (workflows / "main-alpha.yml").read_text(encoding="utf-8").split("permissions:", 1)[0]
        self.assertIn("workflow_dispatch:", legacy)
        self.assertNotIn("push:", legacy)
        self.assertNotIn("pull_request:", legacy)

        def jobs(files):
            selected = set()
            for name, patterns in selections.items():
                for path in files:
                    match = False
                    for pattern in patterns:
                        glob = pattern.removeprefix("!")
                        if "**" not in glob and glob.count("/") != path.count("/"):
                            continue
                        if fnmatchcase(path, glob):
                            match = not pattern.startswith("!")
                    if match:
                        selected.add(name)
            return selected

        cases = [
            (["games/bittitan/play.cpp"], {"bt"}),
            (["games/dangerous_cavern/main.cpp"], {"dc"}),
            (["services/dcaccounts/game_cavern.go"], {"dc"}),
            (["services/dcaccounts/game_bittitan.go"], {"bt"}),
            (["services/dcaccounts/host.go"], {"bt", "dc"}),
            (["engine/src/physics.cpp"], {"engine", "bt", "dc"}),
            (["games/dangerous_cavern/main.cpp", "tests/bittitan_motion_tests.cpp"], {"bt", "dc"}),
            (["games/fabric/game.yaml", "tests/mountain_vista_tests.cpp"], set()),
            (["cmake/tests/Legacy.cmake", "games/exclusive_casino/main.cpp"], set()),
            (["games/birch_demo/pack_main.cpp", "scripts/package.py"], set()),
            (["games/birch_demo/demo_worlds.hpp"], {"engine", "bt", "dc"}),
        ]
        for files, expected in cases:
            with self.subTest(files=files):
                self.assertEqual(jobs(files), expected)

    def test_gpu_stays_in_the_requested_scope(self):
        with patch.object(check.platform, "system", return_value="Windows"):
            configure, _, test = self.commands("--scope", "bt", "--gpu")
        self.assertIn("-DBIRCH_SCOPE=bt", configure)
        self.assertIn("-DBIRCH_GPU_TESTS=ON", configure)
        self.assertEqual(test[0], "ctest")

    def test_failed_build_does_not_test_stale_binaries(self):
        with patch.object(sys, "argv", ["check.py", "--scope", "bt"]), \
                patch.object(check, "tool", side_effect=str), \
                patch.object(check, "run", side_effect=[None, subprocess.CalledProcessError(1, "build")]) as run:
            with self.assertRaises(subprocess.CalledProcessError):
                check.main()
            self.assertEqual(run.call_count, 2)

    def test_demo_package_refuses_unrelated_or_test_disabled_tree(self):
        for scope, testing in (("bt", "ON"), ("legacy", "OFF"), ("engine", "ON")):
            with self.subTest(scope=scope, testing=testing), \
                    patch.object(sys, "argv", ["package.py", "--preset", "release", "--skip-build"]), \
                    patch.object(package, "tool", side_effect=str), patch.object(package, "run") as run, \
                    patch.object(package, "cache_values", return_value={"BIRCH_SCOPE": scope, "BUILD_TESTING": testing}):
                with self.assertRaisesRegex(RuntimeError, "legacy"):
                    package.main()
                run.assert_not_called()


if __name__ == "__main__":
    unittest.main()
