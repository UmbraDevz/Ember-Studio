#!/usr/bin/env python3
"""Test runner for the Ember compiler.

Test files declare their expectations in comments:

  // expect: <text>          next expected line of stdout (in order)
  // stdin: <text>           a line fed to the program's stdin
  // exit: <n>               expected exit code (default 0)
  // runtime-error: <text>   stderr must contain <text>; exit code defaults to 1
  // error@<line>: <text>    compilation must fail with an error on <line> containing <text>
  // warning@<line>: <text>  compilation must report a warning on <line> containing <text>
  // args: <flags>           extra compiler flags

Every program that is expected to compile is built and run both with and
without optimizations, and both builds must behave identically.

Usage: run_tests.py [--target windows|linux] [--runner CMD] <path-to-emberc> [test-file-or-dir ...]

  --target windows   compile with --target=windows (the default on Windows)
  --runner CMD       run test programs through CMD, e.g. "wine" when testing
                     Windows executables on Linux
"""

import os
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.abspath(__file__))
DIRECTIVE = re.compile(r"//\s*(expect|stdin|exit|runtime-error|args|(?:error|warning)@\d+):\s?(.*)$")


def parse(path):
    spec = {"expect": [], "stdin": [], "exit": None, "runtime_error": [], "diags": [], "args": [], "has_expect": False}
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = DIRECTIVE.search(line.rstrip("\n"))
            if not m:
                continue
            key, value = m.group(1), m.group(2)
            if key == "expect":
                spec["expect"].append(value)
                spec["has_expect"] = True
            elif key == "stdin":
                spec["stdin"].append(value)
            elif key == "exit":
                spec["exit"] = int(value)
            elif key == "runtime-error":
                spec["runtime_error"].append(value)
            elif key == "args":
                spec["args"].extend(value.split())
            else:
                kind, lineno = key.split("@")
                spec["diags"].append((kind, int(lineno), value))
    return spec


def check_diags(spec, stderr):
    problems = []
    for kind, lineno, text in spec["diags"]:
        if lineno == 0:  # diagnostic without a source location
            pattern = re.compile(r"\.em: %s: .*%s" % (kind, re.escape(text)))
        else:
            pattern = re.compile(r":%d:\d+: %s: .*%s" % (lineno, kind, re.escape(text)))
        if not pattern.search(stderr):
            problems.append("missing %s on line %d containing %r" % (kind, lineno, text))
    return problems


CONFIG = {"target": "windows" if os.name == "nt" else "linux", "runner": []}


def run_one(emberc, path, tmpdir):
    spec = parse(path)
    expect_compile_error = any(kind == "error" for kind, _, _ in spec["diags"])
    exe = os.path.join(tmpdir, "prog.exe" if CONFIG["target"] == "windows" else "prog")
    results = []
    for opt in (["-O0"], ["-O1"]):
        cmd = [emberc, "--color=never", "--target=" + CONFIG["target"], *opt, *spec["args"], path, "-o", exe]
        comp = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=60)
        if expect_compile_error:
            problems = []
            if comp.returncode == 0:
                problems.append("expected compilation to fail, but it succeeded")
            problems += check_diags(spec, comp.stderr)
            return problems, comp.stderr
        if comp.returncode != 0:
            return ["compilation failed (%s)" % " ".join(opt)], comp.stderr
        problems = check_diags(spec, comp.stderr)
        if problems:
            return problems, comp.stderr

        stdin = "".join(line + "\n" for line in spec["stdin"])
        try:
            run = subprocess.run([*CONFIG["runner"], exe], input=stdin, capture_output=True, text=True, encoding="utf-8", errors="replace",
                                 timeout=120)
        except subprocess.TimeoutExpired:
            return ["program timed out (%s)" % " ".join(opt)], ""
        results.append(run)

        want_exit = spec["exit"]
        if want_exit is None:
            want_exit = 1 if spec["runtime_error"] else 0
        problems = []
        if run.returncode != want_exit:
            problems.append("exit code %d, expected %d" % (run.returncode, want_exit))
        if spec["has_expect"]:
            got = run.stdout.split("\n")
            if got and got[-1] == "":
                got.pop()
            if got != spec["expect"]:
                problems.append("stdout mismatch")
                detail = "--- expected\n%s\n--- got\n%s\n--- stderr\n%s" % (
                    "\n".join(spec["expect"]), "\n".join(got), run.stderr)
                return ["%s (%s)" % (p, " ".join(opt)) for p in problems], detail
        for text in spec["runtime_error"]:
            if text not in run.stderr:
                problems.append("stderr does not contain %r" % text)
        if problems:
            return ["%s (%s)" % (p, " ".join(opt)) for p in problems], run.stderr

    a, b = results
    if (a.stdout, a.returncode) != (b.stdout, b.returncode):
        return ["-O0 and -O1 builds behave differently"], ""
    return [], ""


def collect(paths):
    files = []
    for p in paths:
        if os.path.isdir(p):
            for dirpath, _, names in os.walk(p):
                files += [os.path.join(dirpath, n) for n in names if n.endswith(".em")]
        else:
            files.append(p)
    return sorted(files)


def main():
    args = sys.argv[1:]
    while args and args[0].startswith("--"):
        flag = args.pop(0)
        if flag == "--target" and args:
            CONFIG["target"] = args.pop(0)
        elif flag == "--runner" and args:
            CONFIG["runner"] = shlex.split(args.pop(0))
        else:
            print(__doc__)
            return 2
    if not args:
        print(__doc__)
        return 2
    emberc = os.path.abspath(args[0])
    targets = args[1:] or [ROOT, os.path.join(ROOT, "..", "examples")]
    files = collect(targets)
    failures = 0
    with tempfile.TemporaryDirectory() as tmpdir:
        for path in files:
            name = os.path.relpath(path, os.path.join(ROOT, ".."))
            problems, detail = run_one(emberc, path, tmpdir)
            if problems:
                failures += 1
                print("FAIL  %s" % name)
                for p in problems:
                    print("      - %s" % p)
                if detail:
                    print("      " + detail.replace("\n", "\n      ").rstrip())
            else:
                print("ok    %s" % name)
    print("\n%d passed, %d failed, %d total" % (len(files) - failures, failures, len(files)))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
