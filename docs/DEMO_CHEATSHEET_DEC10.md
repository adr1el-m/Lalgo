# LAlgo Live Demo Cheatsheet — December 10, 2026

Everything is built and verified via `make all` (`39/39` lexer, `13/13` syntax, `7/7` semantic/interpreter tests).

---

## 0. One-Command Build & Verify (Run Before Demo)

```bash
make all
```

---

## 1. Syntax Analyzer Demo (Required Baseline)

### 1A. Valid Program (All 45 EBNF Rules: Input, Output x3, Assign x3, IF/ELSE IF/ELSE, SWITCH, Plain & Nested WHILE, Decl x3)
```bash
./build/lalgo syntax_analyzer/test_valid.lal
./build/lalgo_parser "Symbol Table.txt"
```
*Add `v` at the end (`./build/lalgo_parser "Symbol Table.txt" v`) if Ma'am asks to see the token-by-token collected terminals per statement.*

### 1B. Syntax Error Recovery (Panic Mode) & Error Messages
```bash
./build/lalgo syntax_analyzer/test_errors.lal
./build/lalgo_parser "Symbol Table.txt"
```
Shows `Syntax error on line L, column C: <reason>` and continues parsing all remaining statements.

---

## 2. Semantic Analyzer + Interpreter Demo (Additional Grade)

### 2A. Semantic Rules Table (Criterion 1)
Show [`docs/SEMANTIC_RULES.md`](SEMANTIC_RULES.md) — complete 1-to-1 mapping of all 45 syntactic rules (`R01`–`R45`) to semantic rules (`S01`–`S45`) plus the 11-criterion rubric checklist.

### 2B. Valid Program + Semantic Rules + Live Execution + Symbol Table Value Changes
```bash
./build/lalgo semantic_analyzer/test_semantic_valid.lal
./build/lalgo_semantic "Symbol Table.txt" -v
```
What this demonstrates to Ma'am:
- **Criterion 1 (Semantic Rules):** `-v` prints the semantic rule (`S04`–`S42`) for every statement.
- **Interpreter Execution:** Runs Binary Search (`Found target at index 3`), strict `DECIMAL` division (`7 / 2 = 3.5`), Nested `WHILE` (`6` ticks), and `SWITCH`.
- **Criterion 11 (Changes in Symbol Table Value):** Prints live `[symtab line L] var: old -> new` trace AND the final **Semantic Symbol Table** (`Initial Value` → `Final Value` + `Updates`), also saved to `Semantic Symbol Table.txt`.

### 2C. Interactive `INPUT` Demo (Valid + Runtime Data Type Mismatch)
```bash
./build/lalgo semantic_analyzer/test_semantic_input.lal
./build/lalgo_semantic "Symbol Table.txt" -v
```
- Enter `25` → prints `Next year you will be 26` and updates `age` & `nextAge` in the Symbol Table.
- Re-run `./build/lalgo_semantic "Symbol Table.txt"` and enter `3.14` → `Runtime error: Data Type Mismatch` (strongly typed `INTEGER`).

### 2D. Semantic Errors, Warnings & Full Error Recovery (Prof's Transcript + Rubric Criteria 2–10)
```bash
./build/lalgo semantic_analyzer/test_semantic_errors.lal
./build/lalgo_semantic "Symbol Table.txt"
```
What this demonstrates to Ma'am (every single rubric sub-bullet in one run, with recovery continuing through every statement):
1. **Strongly Typed — Data Type Mismatch** (*Prof's exact example*): `INTEGER x = 5; x = 2.5;` → `Data Type Mismatch -- cannot assign DECIMAL expression to INTEGER target 'x'`.
2. **Multiple / Double Declaration** (*Prof's exact example*): `INTEGER dup = 1; DECIMAL dup;` → `Multiple Declaration -- 'dup' already declared as INTEGER on line 15 (cannot redeclare as DECIMAL)`.
3. **Variable Not Declared**: tested across `Declaration` (`INTEGER badInit = notDeclared + 1;`), `INPUT`, `OUTPUT`, `Assignment`, `IF`, and `WHILE`.
4. **Input & Output Data Type Mismatch**: `INPUT nums;` (into `ARRAY`) and `OUTPUT nums[1.5];` (non-`INTEGER` index).
5. **Warning: Variable Declared But Not Used** (*Prof's exact example*): `INTEGER unusedVar = 99;` → `Semantic warning on line 31, column 9: Variable 'unusedVar' (INTEGER) declared but not used`.
6. **Additional Researched Semantic Errors (Bonus / Criterion 8):**
   - Use of **uninitialized variable** (`INTEGER uninit; OUTPUT uninit;`)
   - **Non-`BOOLEAN` condition** in `IF` and `WHILE`
   - **Division / modulo by zero** (`10 DIV 0`, `5.0 / 0.0`)
   - **Duplicate `CASE` label** & **`CASE` label type mismatch** in `SWITCH`
   - **Invalid array indexing** (indexing non-`ARRAY` variable or using non-`INTEGER` index like `nums[1.5]`)

---

## 3. Quick Reminder from Prof's Transcript
- Have **Group 4 contribution grades** ready to submit when Ma'am asks!
