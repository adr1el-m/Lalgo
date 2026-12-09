# LAlgo Semantic Rules Specification (S01–S45)

**PUP COSC 303 — Group 4**
**Type System:** Strongly Typed (`INTEGER`, `DECIMAL`, `CHARACTER`, `BOOLEAN`, `STRING`, `ARRAY` — no implicit coercions).
**Implementation:** [`semantic_analyzer/lalgo_semantic.c`](../semantic_analyzer/lalgo_semantic.c) (`build/lalgo_semantic`).

---

## 1. One-to-One Semantic Rules for Every Syntactic Rule (Rubric Criterion 1)

| Syntax Rule | Nonterminal | Semantic Rule ID | Semantic Rule & Checks |
| --- | --- | --- | --- |
| `R01` | `Program` | `S01` | Initialize an empty semantic symbol table `SymTab`; analyze every `Statement` in source order with full error recovery; after `EOF`, emit `Semantic warning` for every declared symbol with `used == FALSE`. |
| `R02` | `Statement` | `S02` | Dispatch semantic checking to the matched statement rule (`S04`, `S05`, `S09`, `S13`, `S18`, or `S24`) and preserve error recovery across statements. |
| `R03` | `Block` | `S03` | Analyze each enclosed `Statement` in sequence within the shared program symbol table. |
| `R04` | `InputStmt` | `S04` | Verify `IDENT` exists in `SymTab` (*Variable Not Declared*) and its type is scalar, not `ARRAY` (*Data Type Mismatch*). Mark `initialized = TRUE`, `used = TRUE`. At runtime, validate input spelling strictly matches the declared type (*Data Type Mismatch*) and update `SymTab` value. |
| `R05` | `OutputStmt` | `S05` | Dispatch to `S06`, `S07`, or `S08`. |
| `R06` | `OutputText` | `S06` | `STR_LIT` has type `STRING`; no symbol lookup required. At runtime, print text followed by newline. |
| `R07` | `OutputValue` | `S07` | Check `Reference` via `S39` (*Variable Not Declared*, *Uninitialized Variable*, *Invalid Array Indexing*, *Data Type Mismatch* on index). Mark variable `used = TRUE`. At runtime, evaluate and print value. |
| `R08` | `OutputMixed` | `S08` | Combine `S06` (`STR_LIT`) and `S07` (`Reference`) checks. At runtime, print label text concatenated with evaluated reference value. |
| `R09` | `Assignment` | `S09` | Dispatch to `S10`, `S11`, or `S12`. |
| `R10` | `AssignVariable` | `S10` | Evaluate RHS `Reference` type (`S39`) and LHS `Reference` target (`S39`, write mode). Verify both are declared (*Variable Not Declared*) and `type(LHS) == type(RHS)` strictly (*Data Type Mismatch*). Mark LHS `initialized = TRUE`, `used = TRUE`; update `SymTab` value at runtime. |
| `R11` | `AssignConstant` | `S11` | Evaluate RHS `Literal` type (`S40`) and LHS `Reference` target (`S39`, write mode). Verify LHS is declared and `type(LHS) == type(Literal)` strictly (e.g., `INTEGER` ← `DECIMAL` is rejected as *Data Type Mismatch*). Update `SymTab` value at runtime. |
| `R12` | `AssignExpression` | `S12` | Evaluate RHS `Expression` type (`S29`) and LHS `Reference` target (`S39`, write mode). Verify LHS is declared and `type(LHS) == type(Expression)` strictly (*Data Type Mismatch*). Update `SymTab` value at runtime. |
| `R13` | `Declaration` | `S13` | Dispatch to `S14`, `S15`, or `S16`. |
| `R14` | `DeclareOne` | `S14` | Resolve `Type` (`S17`). Reject if `IDENT` is already in `SymTab` (*Multiple / Double Declaration*). Otherwise insert `(IDENT, Type, initialized=FALSE, used=FALSE)`. |
| `R15` | `DeclareList` | `S15` | Resolve `Type` (`S17`). For each `IDENT` left-to-right, reject if already in `SymTab` (*Multiple / Double Declaration*); otherwise insert `(IDENT, Type, initialized=FALSE, used=FALSE)`. |
| `R16` | `DeclareInit` | `S16` | Resolve `Type` (`S17`) and check initializer `Expression` (`S29`, catching *Variable Not Declared*). Reject if `IDENT` already exists (*Multiple / Double Declaration*). Verify `type(Expression) == Type` strictly (*Data Type Mismatch*). Insert symbol with `initialized = TRUE` (and `elem_type` for `ARRAY`); record initial value in `SymTab` at runtime. |
| `R17` | `Type` | `S17` | Map type keyword to semantic type tag: `INTEGER`, `DECIMAL`, `CHARACTER`, `BOOLEAN`, `ARRAY`, or `STRING`. |
| `R18` | `Conditional` | `S18` | Dispatch to `S20`, `S21`, `S22`, or `S42`. |
| `R19` | `IfHead` | `S19` | Check condition `Expression` (`S29`, catching *Variable Not Declared*). Require `type(Expression) == BOOLEAN` (*Data Type Mismatch*). Analyze body `Block` (`S03`). |
| `R20` | `IfOnly` | `S20` | Apply `S19` to the single `IF` branch. |
| `R21` | `IfElse` | `S21` | Apply `S19` to the `IF` branch and `S03` to the `ELSE` block. |
| `R22` | `IfChain` | `S22` | Apply `S19` to `IF`, `S23` to every `ELSE IF`, and `S03` to the final `ELSE` block. |
| `R23` | `ElseIf` | `S23` | Apply `S19` to the nested `IF` head (condition must be `BOOLEAN`; analyze body block). |
| `R24` | `Loop` | `S24` | Dispatch to `S26` or `S27`. |
| `R25` | `WhileHead` | `S25` | Check loop condition `Expression` (`S29`, catching *Variable Not Declared*). Require `type(Expression) == BOOLEAN` (*Data Type Mismatch*). |
| `R26` | `PlainWhile` | `S26` | Apply `S25` to header and `S03` to loop-free body. At runtime, repeat while condition is `TRUE` (with infinite-loop guard). |
| `R27` | `NestedWhile` | `S27` | Apply `S25` to header and `S28` to nested loop body. At runtime, execute outer and inner loops with live `SymTab` updates. |
| `R28` | `LoopBlock` | `S28` | Apply `S03` to the block containing at least one inner `WHILE` statement. |
| `R29` | `Expression` | `S29` | Check each `Conjunction` (`S30`). If `OR` is present, require both operands to be `BOOLEAN` (*Data Type Mismatch*); result type is `BOOLEAN`. |
| `R30` | `Conjunction` | `S30` | Check each `Negation` (`S31`). If `AND` is present, require both operands to be `BOOLEAN` (*Data Type Mismatch*); result type is `BOOLEAN`. |
| `R31` | `Negation` | `S31` | If `NOT` is present, require operand to be `BOOLEAN` (*Data Type Mismatch*); result type is `BOOLEAN`. Otherwise delegate to `S32`. |
| `R32` | `Equality` | `S32` | Check `Comparison` operands (`S33`). For `==` or `!=`, require `type(left) == type(right)` strictly (*Data Type Mismatch*); result type is `BOOLEAN`. |
| `R33` | `Comparison` | `S33` | Check `Sum` operands (`S34`). For `<`, `<=`, `>`, `>=`, require matching numeric types (`INTEGER`/`INTEGER` or `DECIMAL`/`DECIMAL`, *Data Type Mismatch*); result type is `BOOLEAN`. |
| `R34` | `Sum` | `S34` | Check `Product` operands (`S35`). For `+` or `-`, require matching numeric types (`INTEGER` or `DECIMAL`, *Data Type Mismatch*); result has the same numeric type. |
| `R35` | `Product` | `S35` | Check `Unary` operands (`S36`). For `*`, require matching numeric types. For `/`, require matching numeric types, reject constant zero divisor (*Division by Zero*), result is always `DECIMAL`. For `DIV` and `%`, require `INTEGER` operands, reject constant zero divisor (*Division by Zero*), result is `INTEGER`. |
| `R36` | `Unary` | `S36` | For unary `-`, require `INTEGER` or `DECIMAL` operand (*Data Type Mismatch*); result preserves operand type. Otherwise delegate to `S37`. |
| `R37` | `Power` | `S37` | Check `Primary` (`S38`) and optional `Unary` exponent (`S36`). For `^`, require matching numeric types (*Data Type Mismatch*); result preserves operand type. |
| `R38` | `Primary` | `S38` | Delegate to `S40` (`Literal`), `S39` (`Reference`), `S29` (parenthesized `Expression`), or `S41` (`ArrayLiteral`). |
| `R39` | `Reference` | `S39` | Verify `IDENT` is in `SymTab` (*Variable Not Declared*). On read, mark `used = TRUE` and require `initialized == TRUE` (*Uninitialized Variable*). If indexed (`[expr]`), require `IDENT` is `ARRAY` (*Invalid Array Indexing*), require `type(expr) == INTEGER` (*Data Type Mismatch*), and check runtime bounds (`0 <= i < len`). |
| `R40` | `Literal` | `S40` | Assign exact constant type: `INT_LIT` → `INTEGER`, `DEC_LIT` → `DECIMAL`, `CHAR_LIT` → `CHARACTER`, `STR_LIT` → `STRING`, `TRUE`/`FALSE` → `BOOLEAN`. |
| `R41` | `ArrayLiteral` | `S41` | Check every element expression (`S29`); require all elements to have the same uniform type (*Data Type Mismatch*). Result type is `ARRAY` with recorded `elem_type`. |
| `R42` | `SwitchStmt` | `S42` | Check selector `Reference` (`S39`). Reject `DECIMAL` or `ARRAY` selector (*Invalid SWITCH Selector*). Verify every `SwitchCase` (`S43`) matches selector type and has no duplicate labels (*Duplicate CASE Label*). Check `SwitchDefault` (`S44`). |
| `R43` | `SwitchCase` | `S43` | Resolve `CaseLabel` type (`S45`), verify `type(label) == type(selector)` (*Data Type Mismatch*), verify uniqueness among prior cases (*Duplicate CASE Label*), and analyze arm statements (`S03`). |
| `R44` | `SwitchDefault` | `S44` | Analyze all statements in the `DEFAULT` arm (`S03`). |
| `R45` | `CaseLabel` | `S45` | Assign constant type to case label (`[-]INT_LIT` → `INTEGER`, `CHAR_LIT` → `CHARACTER`, `STR_LIT` → `STRING`, `TRUE`/`FALSE` → `BOOLEAN`). |

---

## 2. Direct Mapping to Ma'am's Semantic Analyzer Rubric (Criteria 1–11)

| # | Rubric Criterion | Where Demonstrated Tomorrow |
| --- | --- | --- |
| **1** | Semantic rule for every syntactic rule | Table above (`R01`–`R45` → `S01`–`S45`) + live `-v` output in `build/lalgo_semantic` |
| **2** | Input Statement: Data Type Mismatch; Variable Not Declared | `test_semantic_errors.lal` (`INPUT ghost;`, `INPUT nums;`) + live `test_semantic_input.lal` (type `3.14` into `INTEGER`) |
| **3** | Output Statement: Data Type Mismatch; Variable Not Declared | `test_semantic_errors.lal` (`OUTPUT missing;`, `OUTPUT nums[1.5];`) |
| **4** | Assignment Statement: Data Type Mismatch; Variable Not Declared | `test_semantic_errors.lal` (`x = 2.5;`, `SET x = "hello";`, `unknown = 10;`) |
| **5** | Condition Statement: Data Type Mismatch; Variable Not Declared | `test_semantic_errors.lal` (`IF (x)`, `IF (undeclaredFlag)`, `SWITCH` `CASE "wrong":`) |
| **6** | Iterative Statement: Data Type Mismatch; Variable Not Declared | `test_semantic_errors.lal` (`WHILE (10)`, `WHILE (noVar < 5)`) |
| **7** | Declaration Statement: Data Type Mismatch; Variable Not Declared; Double Declaration; Warning: Variable declared but not used | `test_semantic_errors.lal` (`INTEGER count = 3.14;`, `INTEGER badInit = notDeclared + 1;`, `INTEGER dup = 1; DECIMAL dup;`, `INTEGER unusedVar = 99;`) |
| **8** | Additional Semantic Errors (Optional) | Uninitialized variable, Division/Modulo by zero, Duplicate `CASE` label, Invalid array indexing, Runtime array out-of-bounds |
| **9** | Error Recovery | `test_semantic_errors.lal` continues reporting all errors & warnings through the final line |
| **10** | Error Messages | `Semantic error on line L, column C: <Category> -- <reason>` and `Semantic warning on line L, column C: ...` |
| **11** | Changes in Symbol Table value | `test_semantic_valid.lal` (`-v` live trace `[symtab line L] var: old -> new`, printed `SEMANTIC SYMBOL TABLE`, and `Semantic Symbol Table.txt`) |
