#!/usr/bin/env python3
"""Automated test suite for LAlgo Semantic Analyzer & Interpreter (build/lalgo_semantic)."""

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LEXER = ROOT / "build" / "lalgo"
SEMANTIC = ROOT / "build" / "lalgo_semantic"


def run_pipeline(source_text: str, stdin_text: str = "", extra_args=None):
    extra_args = extra_args or []
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        src = tmp_path / "prog.lal"
        src.write_text(source_text, encoding="utf-8")

        lex_proc = subprocess.run(
            [str(LEXER), str(src)],
            cwd=tmp_path,
            capture_output=True,
            text=True,
            check=False,
        )
        assert lex_proc.returncode == 0, f"Lexer failed:\n{lex_proc.stdout}\n{lex_proc.stderr}"

        sem_proc = subprocess.run(
            [str(SEMANTIC), "Symbol Table.txt", *extra_args],
            cwd=tmp_path,
            input=stdin_text,
            capture_output=True,
            text=True,
            check=False,
        )
        symtab_path = tmp_path / "Semantic Symbol Table.txt"
        symtab_text = symtab_path.read_text(encoding="utf-8") if symtab_path.exists() else ""
        return sem_proc.returncode, sem_proc.stdout, sem_proc.stderr, symtab_text


def run_file_pipeline(lal_path: Path, stdin_text: str = "", extra_args=None):
    return run_pipeline(lal_path.read_text(encoding="utf-8"), stdin_text=stdin_text, extra_args=extra_args)


def test_valid_demo():
    rc, out, err, symtab = run_file_pipeline(ROOT / "semantic_analyzer" / "test_semantic_valid.lal", extra_args=["-v"])
    assert rc == 0, f"Expected exit 0, got {rc}\n{out}\n{err}"
    assert "Semantic summary: 0 error(s), 0 warning(s)" in out
    assert "Found target at index 3" in out
    assert "Real quotient (7 / 2) = 3.5" in out
    assert "Nested loop ticks = 6" in out
    assert "2\n" in out
    assert "S16 DeclareInit" in out
    assert "S27 NestedWhile" in out
    assert "S42 SwitchStmt" in out
    assert "totalTicks" in symtab and "6" in symtab


def test_error_demo_recovery():
    rc, out, _, _ = run_file_pipeline(ROOT / "semantic_analyzer" / "test_semantic_errors.lal")
    assert rc == 1, f"Expected exit 1, got {rc}\n{out}"
    expected_snippets = [
        "Data Type Mismatch -- cannot initialize INTEGER variable 'count' with DECIMAL",
        "Variable Not Declared -- 'notDeclared' is used before declaration",
        "Data Type Mismatch -- cannot assign DECIMAL expression to INTEGER target 'x'",
        "Data Type Mismatch -- cannot assign STRING expression to INTEGER target 'x'",
        "Data Type Mismatch -- cannot initialize DECIMAL variable 'avg' with INTEGER",
        "Multiple Declaration -- 'dup' already declared as INTEGER",
        "Variable Not Declared -- INPUT target 'ghost' is not declared",
        "Data Type Mismatch -- cannot INPUT directly into ARRAY variable 'nums'",
        "Variable Not Declared -- 'missing' is used before declaration",
        "Variable Not Declared -- 'unknown' is used before declaration",
        "Semantic warning on line 31, column 9: Variable 'unusedVar' (INTEGER) declared but not used",
        "Uninitialized Variable -- variable 'uninit' is read before being initialized",
        "Data Type Mismatch -- IF condition must be BOOLEAN, got INTEGER",
        "Data Type Mismatch -- WHILE condition must be BOOLEAN, got INTEGER",
        "Division by Zero -- constant zero divisor in 'DIV'",
        "Division by Zero -- constant zero divisor in '/'",
        "Duplicate CASE Label",
        "Data Type Mismatch -- CASE label type STRING does not match SWITCH selector type INTEGER",
        "Invalid Array Indexing -- 'x' is of type INTEGER",
        "Data Type Mismatch -- array index for 'nums' must be INTEGER, got DECIMAL",
    ]
    for snippet in expected_snippets:
        assert snippet in out, f"Missing expected diagnostic: {snippet}\nFull output:\n{out}"


def test_strongly_typed_int_float_mismatch():
    code = """
    INTEGER x = 5;
    x = 3.5;
    OUTPUT x;
    """
    rc, out, _, _ = run_pipeline(code)
    assert rc == 1
    assert "Data Type Mismatch" in out
    assert "cannot assign DECIMAL expression to INTEGER target 'x'" in out


def test_multiple_declaration_other_type():
    code = """
    INTEGER a = 1;
    DECIMAL a;
    OUTPUT a;
    """
    rc, out, _, _ = run_pipeline(code)
    assert rc == 1
    assert "Multiple Declaration" in out
    assert "'a' already declared as INTEGER" in out


def test_unused_variable_warning_still_runs():
    code = """
    INTEGER used = 10;
    INTEGER idle = 20;
    OUTPUT used;
    """
    rc, out, _, _ = run_pipeline(code)
    assert rc == 0, f"Warnings alone should not block execution:\n{out}"
    assert "Semantic summary: 0 error(s), 1 warning(s)" in out
    assert "Variable 'idle' (INTEGER) declared but not used" in out
    assert "10\n" in out


def test_runtime_input_valid_and_type_mismatch():
    input_file = ROOT / "semantic_analyzer" / "test_semantic_input.lal"
    rc_ok, out_ok, _, sym_ok = run_file_pipeline(input_file, stdin_text="25\n")
    assert rc_ok == 0, f"Expected valid INPUT to succeed:\n{out_ok}"
    assert "Next year you will be 26" in out_ok
    assert "25" in sym_ok and "26" in sym_ok

    rc_bad, out_bad, _, _ = run_file_pipeline(input_file, stdin_text="3.14\n")
    assert rc_bad == 1, f"Expected float INPUT into INTEGER to fail:\n{out_bad}"
    assert "Runtime error" in out_bad
    assert "Data Type Mismatch" in out_bad


def test_array_element_assignment_and_bounds():
    code_ok = """
    ARRAY nums = [10, 20, 30];
    nums[1] = 99;
    OUTPUT nums[1];
    """
    rc, out, _, sym = run_pipeline(code_ok)
    assert rc == 0, out
    assert "99\n" in out
    assert "[10, 99, 30]" in sym

    code_oob = """
    ARRAY nums = [10, 20];
    OUTPUT nums[5];
    """
    rc2, out2, _, _ = run_pipeline(code_oob)
    assert rc2 == 1
    assert "Array Index Out of Bounds" in out2


def main():
    tests = [
        ("semantic: valid demo + interpreter + symtab updates", test_valid_demo),
        ("semantic: error demo + full recovery + all rubric checks", test_error_demo_recovery),
        ("semantic: strongly typed INTEGER <- DECIMAL rejected", test_strongly_typed_int_float_mismatch),
        ("semantic: multiple declaration as different type", test_multiple_declaration_other_type),
        ("semantic: declared-but-not-used warning", test_unused_variable_warning_still_runs),
        ("semantic: runtime INPUT valid & strict type mismatch", test_runtime_input_valid_and_type_mismatch),
        ("semantic: array update & out-of-bounds check", test_array_element_assignment_and_bounds),
    ]
    for name, fn in tests:
        fn()
        print(f"PASS {name}")
    print(f"{len(tests)}/{len(tests)} semantic/interpreter cases passed")


if __name__ == "__main__":
    main()
