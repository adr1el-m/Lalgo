/*
 * lalgo_semantic.c -- LAlgo Semantic Analyzer & Interpreter (C99)
 *
 * PUP COSC 303 - Group 4
 *
 * HOW IT WORKS (maps to the Semantic Analyzer Rubric, Criteria 1-11 + Interpreter)
 *   Input:  Reads "Symbol Table.txt" produced by the unified DFA lexer (build/lalgo).
 *   Pass 1: Recursive-descent AST builder covering all 45 EBNF rules (R01-R45).
 *   Pass 2: Strongly-typed Semantic Analyzer (S01-S45) with full error recovery:
 *             - Data Type Mismatch (strictly typed: INTEGER != DECIMAL, etc.)
 *             - Variable Not Declared (Input, Output, Assignment, IF, WHILE, SWITCH, Decl)
 *             - Multiple / Double Declaration (same or different data type)
 *             - Warning: Variable declared but not used
 *             - Additional Semantic Errors:
 *                 * Use of uninitialized variable
 *                 * Division / modulo by zero (constant & runtime)
 *                 * Duplicate CASE label & invalid SWITCH selector type
 *                 * Invalid array indexing (non-ARRAY target or non-INTEGER index)
 *                 * Non-BOOLEAN condition in IF / ELSE IF / WHILE
 *   Pass 3: Tree-walking Interpreter (runs when 0 syntax & 0 semantic errors):
 *             - Executes all LAlgo statements and expressions
 *             - Enforces strict runtime type checking on INPUT
 *             - Logs all Symbol Table value changes (Criterion 11)
 *             - Writes "Semantic Symbol Table.txt" with initial -> final values
 *
 * BUILD :  cc -std=c99 -Wall -Wextra -Wpedantic -Werror semantic_analyzer/lalgo_semantic.c -lm -o build/lalgo_semantic
 * RUN   :  ./build/lalgo program.lal
 *          ./build/lalgo_semantic                       (analyze + run)
 *          ./build/lalgo_semantic "Symbol Table.txt" -v (verbose: print semantic rules + value trace)
 *          ./build/lalgo_semantic "Symbol Table.txt" --check-only
 */

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ========================================================================== */
/* 1. TOKENS & SYMBOL TABLE READER (same contract as lalgo_parser.c)          */
/* ========================================================================== */

#define TOKS(X)                                                               \
    X(IDENT) X(INTEGER) X(DECIMAL) X(STRING) X(CHAR) X(TRUE) X(FALSE)         \
    X(KW_INTEGER) X(KW_DECIMAL) X(KW_CHARACTER) X(KW_BOOLEAN) X(KW_ARRAY)     \
    X(KW_STRING) X(KW_IF) X(KW_ELSE) X(KW_WHILE) X(KW_FOR) X(KW_SWITCH)       \
    X(KW_CASE) X(KW_DEFAULT) X(KW_BREAK) X(KW_INPUT) X(KW_OUTPUT)             \
    X(DIV) X(AND) X(OR) X(NOT) X(PLUS) X(MINUS) X(STAR) X(SLASH) X(PERCENT)   \
    X(CARET) X(ASSIGN) X(EQ) X(NEQ) X(LT) X(GT) X(LE) X(GE)                   \
    X(LPAREN) X(RPAREN) X(LBRACKET) X(RBRACKET) X(LBRACE) X(RBRACE)           \
    X(COMMA) X(SEMICOLON) X(COLON) X(DOT) X(NOISE_SET) X(NOISE_THE)           \
    X(RES_ALGORITHM) X(RES_RETURN) X(RES_TRACE) X(RES_INVARIANT)              \
    X(INVALID) X(LINE_COMMENT) X(BLOCK_COMMENT) X(EOF)

#define X_ENUM(n) K_##n,
#define X_NAME(n) #n,
enum { TOKS(X_ENUM) NUM_TT };
static const char *TT_NAME[] = { TOKS(X_NAME) };

typedef struct {
    int type;
    int line;
    int col;
    char *lex;
} Tok;

static Tok *TOKS_BUF = NULL;
static int  TOKS_LEN = 0;
static int  TOKS_CAP = 0;
static int  CUR_POS  = 0;

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) { fprintf(stderr, "out of memory\n"); exit(2); }
    return p;
}

static void *xcalloc(size_t count, size_t size)
{
    void *p = calloc(count ? count : 1, size ? size : 1);
    if (!p) { fprintf(stderr, "out of memory\n"); exit(2); }
    return p;
}

static void *xrealloc(void *ptr, size_t n)
{
    void *p = realloc(ptr, n ? n : 1);
    if (!p) { fprintf(stderr, "out of memory\n"); exit(2); }
    return p;
}

static char *dup_str(const char *s)
{
    size_t len = strlen(s);
    char *d = xmalloc(len + 1);
    memcpy(d, s, len + 1);
    return d;
}

static int type_of_tok(const char *name)
{
    int i;
    for (i = 0; i < NUM_TT; i++)
        if (strcmp(TT_NAME[i], name) == 0) return i;
    return K_INVALID;
}

static void push_tok(Tok t)
{
    if (TOKS_LEN == TOKS_CAP) {
        TOKS_CAP = TOKS_CAP ? TOKS_CAP * 2 : 256;
        TOKS_BUF = xrealloc(TOKS_BUF, (size_t)TOKS_CAP * sizeof(Tok));
    }
    TOKS_BUF[TOKS_LEN++] = t;
}

static int load_symbol_table(const char *path)
{
    FILE *fin = fopen(path, "r");
    char *line = NULL;
    size_t cap = 4096;
    int in_table = 0;
    int last_line = 1, last_col = 1;

    if (!fin) {
        fprintf(stderr, "cannot open symbol table '%s' (run the lexer first)\n", path);
        return 0;
    }

    line = xmalloc(cap);
    while (fgets(line, (int)cap, fin)) {
        size_t n = strlen(line);
        while (n > 0 && line[n - 1] != '\n' && !feof(fin)) {
            cap *= 2;
            line = xrealloc(line, cap);
            if (!fgets(line + n, (int)(cap - n), fin)) break;
            n += strlen(line + n);
        }
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = '\0';
        if (!in_table) {
            if (strncmp(line, "---", 3) == 0) in_table = 1;
            continue;
        }
        if (n == 0) continue;
        if (strncmp(line, "Total entries", 13) == 0) break;

        char *p_cur = line;
        char name[32];
        int k = 0, ln = 1, cl = 1;
        while (*p_cur >= '0' && *p_cur <= '9') p_cur++;
        if (p_cur == line || *p_cur != ' ') continue;
        while (*p_cur == ' ') p_cur++;
        while (*p_cur && *p_cur != ' ' && k < (int)sizeof(name) - 1) name[k++] = *p_cur++;
        name[k] = '\0';
        if (k == 0) continue;

        char *pos = NULL;
        for (char *s = p_cur; *s; s++) {
            if (s[0] == ' ' && s[1] >= '0' && s[1] <= '9') {
                char *q = s + 1;
                while (*q >= '0' && *q <= '9') q++;
                if (*q == ':' && q[1] >= '0' && q[1] <= '9') {
                    char *r = q + 1;
                    while (*r >= '0' && *r <= '9') r++;
                    if (*r == ' ') { pos = s + 1; p_cur = r; break; }
                }
            }
        }
        if (!pos || sscanf(pos, "%d:%d", &ln, &cl) != 2) continue;
        while (*p_cur == ' ') p_cur++;

        int tt = type_of_tok(name);
        last_line = ln;
        last_col = cl;
        if (tt == K_LINE_COMMENT || tt == K_BLOCK_COMMENT) continue;

        Tok t;
        t.type = tt;
        t.line = ln;
        t.col  = cl;
        t.lex  = dup_str(p_cur);
        push_tok(t);
    }

    Tok eof_t;
    eof_t.type = K_EOF;
    eof_t.line = last_line;
    eof_t.col  = last_col;
    eof_t.lex  = dup_str("");
    push_tok(eof_t);

    free(line);
    fclose(fin);
    return 1;
}

/* ========================================================================== */
/* 2. DATA TYPES & AST                                                        */
/* ========================================================================== */

typedef enum {
    TY_ERR = 0,
    TY_UNKNOWN,
    TY_INT,
    TY_DEC,
    TY_CHAR,
    TY_BOOL,
    TY_STR,
    TY_ARRAY
} ValType;

static const char *type_name(ValType t)
{
    switch (t) {
        case TY_INT:     return "INTEGER";
        case TY_DEC:     return "DECIMAL";
        case TY_CHAR:    return "CHARACTER";
        case TY_BOOL:    return "BOOLEAN";
        case TY_STR:     return "STRING";
        case TY_ARRAY:   return "ARRAY";
        case TY_UNKNOWN: return "UNKNOWN";
        default:         return "ERROR";
    }
}

typedef enum {
    E_INT,
    E_DEC,
    E_CHAR,
    E_STR,
    E_BOOL,
    E_REF,
    E_ARRAY_LIT,
    E_UNARY,
    E_BINARY
} ExprKind;

typedef struct Expr Expr;
struct Expr {
    ExprKind kind;
    int line, col;
    /* literals / ref */
    long long ival;
    double    dval;
    char      cval;
    int       bval;
    char     *sval;      /* unquoted string or identifier name */
    Expr     *index;     /* for E_REF: optional array index */
    /* unary / binary */
    int       op;        /* token type K_PLUS, K_MINUS, K_NOT, etc. */
    Expr     *left;
    Expr     *right;
    /* array literal */
    Expr    **items;
    int       item_count;
    /* inferred semantic type */
    ValType   sem_type;
    ValType   sem_elem_type;
};

typedef enum {
    ST_DECL_ONE,
    ST_DECL_LIST,
    ST_DECL_INIT,
    ST_INPUT,
    ST_OUTPUT,
    ST_ASSIGN,
    ST_IF,
    ST_WHILE,
    ST_SWITCH
} StmtKind;

typedef struct Stmt Stmt;

typedef struct {
    Stmt **items;
    int    count;
    int    cap;
} StmtList;

typedef struct {
    Expr    *cond;
    int      line, col;
    StmtList body;
} IfBranch;

typedef struct {
    Expr    *label;     /* E_INT, E_CHAR, E_STR, or E_BOOL */
    int      line, col;
    StmtList body;
} SwitchCase;

struct Stmt {
    StmtKind kind;
    int line, col;
    /* declaration */
    ValType  decl_type;
    char   **names;
    int     *name_lines;
    int     *name_cols;
    int      name_count;
    Expr    *init_expr;
    /* input */
    char    *in_name;
    int      in_line, in_col;
    /* output */
    int      out_form;   /* 1=text, 2=value, 3=mixed */
    char    *out_text;
    Expr    *out_ref;
    /* assignment */
    Expr    *lhs_ref;
    Expr    *rhs_expr;
    int      assign_shape; /* 1=const, 2=var, 0=expr */
    /* if */
    IfBranch *branches;
    int       branch_count;
    int       has_else;
    StmtList  else_body;
    /* while */
    Expr     *while_cond;
    StmtList  while_body;
    int       is_nested;
    /* switch */
    Expr       *sw_selector;
    SwitchCase *cases;
    int         case_count;
    StmtList    default_body;
};

static void stmtlist_push(StmtList *list, Stmt *s)
{
    if (!s) return;
    if (list->count == list->cap) {
        list->cap = list->cap ? list->cap * 2 : 8;
        list->items = xrealloc(list->items, (size_t)list->cap * sizeof(Stmt *));
    }
    list->items[list->count++] = s;
}

/* ========================================================================== */
/* 3. DIAGNOSTICS                                                             */
/* ========================================================================== */

static int SYNTAX_ERRORS   = 0;
static int SEMANTIC_ERRORS = 0;
static int SEMANTIC_WARNS  = 0;
static int RUNTIME_ERRORS  = 0;
static int VERBOSE         = 0;

static void syntax_err(const Tok *t, const char *fmt, ...)
{
    va_list ap;
    SYNTAX_ERRORS++;
    printf("Syntax error on line %d, column %d: ", t->line, t->col);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static void sem_err(int line, int col, const char *category, const char *fmt, ...)
{
    va_list ap;
    SEMANTIC_ERRORS++;
    printf("Semantic error on line %d, column %d: %s -- ", line, col, category);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static void sem_warn(int line, int col, const char *fmt, ...)
{
    va_list ap;
    SEMANTIC_WARNS++;
    printf("Semantic warning on line %d, column %d: ", line, col);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static void runtime_err(int line, int col, const char *category, const char *fmt, ...)
{
    va_list ap;
    RUNTIME_ERRORS++;
    printf("Runtime error on line %d, column %d: %s -- ", line, col, category);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static void log_rule(int line, const char *rule_id, const char *desc)
{
    if (VERBOSE) {
        printf("  [line %-3d] %-20s %s\n", line, rule_id, desc);
    }
}

/* ========================================================================== */
/* 4. RECURSIVE-DESCENT PARSER -> AST (R01-R45)                               */
/* ========================================================================== */

static Tok *cur_tok(void) { return &TOKS_BUF[CUR_POS]; }
static int  cur_tt(void)  { return TOKS_BUF[CUR_POS].type; }

static int accept_tt(int tt)
{
    if (cur_tt() == tt) { CUR_POS++; return 1; }
    return 0;
}

static int expect_tt(int tt, const char *what)
{
    if (cur_tt() == tt) { CUR_POS++; return 1; }
    syntax_err(cur_tok(), "expected %s (found '%s')", what, cur_tok()->lex);
    return 0;
}

static int is_type_tok(int tt)
{
    return tt >= K_KW_INTEGER && tt <= K_KW_STRING;
}

static ValType tok_to_valtype(int tt)
{
    switch (tt) {
        case K_KW_INTEGER:   return TY_INT;
        case K_KW_DECIMAL:   return TY_DEC;
        case K_KW_CHARACTER: return TY_CHAR;
        case K_KW_BOOLEAN:   return TY_BOOL;
        case K_KW_ARRAY:     return TY_ARRAY;
        case K_KW_STRING:    return TY_STR;
        default:             return TY_ERR;
    }
}

static char *unquote_str(const char *lex)
{
    size_t len = strlen(lex);
    if (len >= 2 && lex[0] == '"' && lex[len - 1] == '"') {
        char *s = xmalloc(len - 1);
        memcpy(s, lex + 1, len - 2);
        s[len - 2] = '\0';
        return s;
    }
    return dup_str(lex);
}

static char unquote_char(const char *lex)
{
    size_t len = strlen(lex);
    if (len >= 3 && lex[0] == '\'' && lex[len - 1] == '\'') return lex[1];
    return '\0';
}

static void sync_stmt(void)
{
    while (cur_tt() != K_EOF && cur_tt() != K_SEMICOLON && cur_tt() != K_RBRACE) {
        CUR_POS++;
    }
    if (cur_tt() == K_SEMICOLON) CUR_POS++;
}

static Expr *parse_expression(void);
static Stmt *parse_statement(void);

static Expr *new_expr(ExprKind kind, const Tok *t)
{
    Expr *e = xcalloc(1, sizeof(Expr));
    e->kind = kind;
    e->line = t->line;
    e->col  = t->col;
    return e;
}

static Expr *parse_reference(void)
{
    Tok *t = cur_tok();
    Expr *e = new_expr(E_REF, t);
    if (!expect_tt(K_IDENT, "identifier")) {
        e->sval = dup_str("");
        return e;
    }
    e->sval = dup_str(t->lex);
    if (accept_tt(K_LBRACKET)) {
        e->index = parse_expression();
        expect_tt(K_RBRACKET, "']'");
    }
    return e;
}

static Expr *parse_primary(void)
{
    Tok *t = cur_tok();
    if (t->type == K_INTEGER) {
        CUR_POS++;
        Expr *e = new_expr(E_INT, t);
        e->ival = strtoll(t->lex, NULL, 10);
        return e;
    }
    if (t->type == K_DECIMAL) {
        CUR_POS++;
        Expr *e = new_expr(E_DEC, t);
        e->dval = strtod(t->lex, NULL);
        return e;
    }
    if (t->type == K_CHAR) {
        CUR_POS++;
        Expr *e = new_expr(E_CHAR, t);
        e->cval = unquote_char(t->lex);
        return e;
    }
    if (t->type == K_STRING) {
        CUR_POS++;
        Expr *e = new_expr(E_STR, t);
        e->sval = unquote_str(t->lex);
        return e;
    }
    if (t->type == K_TRUE || t->type == K_FALSE) {
        CUR_POS++;
        Expr *e = new_expr(E_BOOL, t);
        e->bval = (t->type == K_TRUE) ? 1 : 0;
        return e;
    }
    if (t->type == K_IDENT) {
        return parse_reference();
    }
    if (accept_tt(K_LPAREN)) {
        Expr *inner = parse_expression();
        expect_tt(K_RPAREN, "')'");
        return inner;
    }
    if (accept_tt(K_LBRACKET)) {
        Expr *arr = new_expr(E_ARRAY_LIT, t);
        int cap = 0;
        if (cur_tt() != K_RBRACKET && cur_tt() != K_EOF) {
            for (;;) {
                if (arr->item_count == cap) {
                    cap = cap ? cap * 2 : 8;
                    arr->items = xrealloc(arr->items, (size_t)cap * sizeof(Expr *));
                }
                arr->items[arr->item_count++] = parse_expression();
                if (!accept_tt(K_COMMA)) break;
            }
        }
        expect_tt(K_RBRACKET, "']'");
        return arr;
    }
    syntax_err(t, "expected a primary expression (found '%s')", t->lex);
    if (cur_tt() != K_EOF && cur_tt() != K_SEMICOLON && cur_tt() != K_RPAREN && cur_tt() != K_RBRACE)
        CUR_POS++;
    return new_expr(E_INT, t);
}

static Expr *parse_unary(void);

static Expr *parse_power(void)
{
    Expr *left = parse_primary();
    if (cur_tt() == K_CARET) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_BINARY, op);
        e->op = K_CARET;
        e->left = left;
        e->right = parse_unary();
        return e;
    }
    return left;
}

static Expr *parse_unary(void)
{
    if (cur_tt() == K_MINUS) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_UNARY, op);
        e->op = K_MINUS;
        e->left = parse_unary();
        return e;
    }
    return parse_power();
}

static Expr *parse_product(void)
{
    Expr *left = parse_unary();
    while (cur_tt() == K_STAR || cur_tt() == K_SLASH ||
           cur_tt() == K_PERCENT || cur_tt() == K_DIV) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_BINARY, op);
        e->op = op->type;
        e->left = left;
        e->right = parse_unary();
        left = e;
    }
    return left;
}

static Expr *parse_sum(void)
{
    Expr *left = parse_product();
    while (cur_tt() == K_PLUS || cur_tt() == K_MINUS) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_BINARY, op);
        e->op = op->type;
        e->left = left;
        e->right = parse_product();
        left = e;
    }
    return left;
}

static Expr *parse_comparison(void)
{
    Expr *left = parse_sum();
    while (cur_tt() == K_LT || cur_tt() == K_LE ||
           cur_tt() == K_GT || cur_tt() == K_GE) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_BINARY, op);
        e->op = op->type;
        e->left = left;
        e->right = parse_sum();
        left = e;
    }
    return left;
}

static Expr *parse_equality(void)
{
    Expr *left = parse_comparison();
    while (cur_tt() == K_EQ || cur_tt() == K_NEQ) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_BINARY, op);
        e->op = op->type;
        e->left = left;
        e->right = parse_comparison();
        left = e;
    }
    return left;
}

static Expr *parse_negation(void)
{
    if (cur_tt() == K_NOT) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_UNARY, op);
        e->op = K_NOT;
        e->left = parse_negation();
        return e;
    }
    return parse_equality();
}

static Expr *parse_conjunction(void)
{
    Expr *left = parse_negation();
    while (cur_tt() == K_AND) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_BINARY, op);
        e->op = K_AND;
        e->left = left;
        e->right = parse_negation();
        left = e;
    }
    return left;
}

static Expr *parse_expression(void)
{
    Expr *left = parse_conjunction();
    while (cur_tt() == K_OR) {
        Tok *op = cur_tok();
        CUR_POS++;
        Expr *e = new_expr(E_BINARY, op);
        e->op = K_OR;
        e->left = left;
        e->right = parse_conjunction();
        left = e;
    }
    return left;
}

static void parse_block_into(StmtList *list)
{
    expect_tt(K_LBRACE, "'{'");
    while (cur_tt() != K_RBRACE && cur_tt() != K_EOF) {
        int before = CUR_POS;
        Stmt *s = parse_statement();
        stmtlist_push(list, s);
        if (CUR_POS == before && cur_tt() != K_RBRACE) CUR_POS++;
    }
    expect_tt(K_RBRACE, "'}'");
}

static Stmt *parse_declaration(void)
{
    Tok *t0 = cur_tok();
    ValType vt = tok_to_valtype(t0->type);
    CUR_POS++;

    Stmt *s = xcalloc(1, sizeof(Stmt));
    s->line = t0->line;
    s->col  = t0->col;
    s->decl_type = vt;

    int cap = 4;
    s->names = xmalloc((size_t)cap * sizeof(char *));
    s->name_lines = xmalloc((size_t)cap * sizeof(int));
    s->name_cols  = xmalloc((size_t)cap * sizeof(int));

    Tok *id = cur_tok();
    if (!expect_tt(K_IDENT, "variable name after type")) { sync_stmt(); return s; }
    s->names[0] = dup_str(id->lex);
    s->name_lines[0] = id->line;
    s->name_cols[0]  = id->col;
    s->name_count = 1;

    if (accept_tt(K_SEMICOLON)) {
        s->kind = ST_DECL_ONE;
        return s;
    }
    if (cur_tt() == K_COMMA) {
        s->kind = ST_DECL_LIST;
        while (accept_tt(K_COMMA)) {
            Tok *nid = cur_tok();
            if (!expect_tt(K_IDENT, "variable name after ','")) break;
            if (s->name_count == cap) {
                cap *= 2;
                s->names = xrealloc(s->names, (size_t)cap * sizeof(char *));
                s->name_lines = xrealloc(s->name_lines, (size_t)cap * sizeof(int));
                s->name_cols  = xrealloc(s->name_cols, (size_t)cap * sizeof(int));
            }
            s->names[s->name_count] = dup_str(nid->lex);
            s->name_lines[s->name_count] = nid->line;
            s->name_cols[s->name_count]  = nid->col;
            s->name_count++;
        }
        expect_tt(K_SEMICOLON, "';'");
        return s;
    }
    if (accept_tt(K_ASSIGN)) {
        s->kind = ST_DECL_INIT;
        s->init_expr = parse_expression();
        expect_tt(K_SEMICOLON, "';'");
        return s;
    }
    syntax_err(cur_tok(), "expected ';', ',' or '=' in declaration");
    sync_stmt();
    s->kind = ST_DECL_ONE;
    return s;
}

static Stmt *parse_input(void)
{
    Tok *t0 = cur_tok();
    CUR_POS++;
    Stmt *s = xcalloc(1, sizeof(Stmt));
    s->kind = ST_INPUT;
    s->line = t0->line;
    s->col  = t0->col;
    Tok *id = cur_tok();
    if (expect_tt(K_IDENT, "variable name after INPUT")) {
        s->in_name = dup_str(id->lex);
        s->in_line = id->line;
        s->in_col  = id->col;
    } else {
        s->in_name = dup_str("");
        s->in_line = id->line;
        s->in_col  = id->col;
    }
    expect_tt(K_SEMICOLON, "';'");
    return s;
}

static Stmt *parse_output(void)
{
    Tok *t0 = cur_tok();
    CUR_POS++;
    accept_tt(K_NOISE_THE);
    Stmt *s = xcalloc(1, sizeof(Stmt));
    s->kind = ST_OUTPUT;
    s->line = t0->line;
    s->col  = t0->col;

    if (cur_tt() == K_STRING) {
        s->out_text = unquote_str(cur_tok()->lex);
        CUR_POS++;
        if (accept_tt(K_SEMICOLON)) {
            s->out_form = 1;
            return s;
        }
        if (accept_tt(K_COMMA)) {
            s->out_form = 3;
            s->out_ref = parse_reference();
            expect_tt(K_SEMICOLON, "';'");
            return s;
        }
        syntax_err(cur_tok(), "expected ',' or ';' after string in OUTPUT");
        sync_stmt();
        return s;
    }
    if (cur_tt() == K_IDENT) {
        s->out_form = 2;
        s->out_ref = parse_reference();
        expect_tt(K_SEMICOLON, "';'");
        return s;
    }
    syntax_err(cur_tok(), "expected string or variable after OUTPUT");
    sync_stmt();
    return s;
}

static Stmt *parse_assignment(void)
{
    Tok *t0 = cur_tok();
    accept_tt(K_NOISE_SET);
    Stmt *s = xcalloc(1, sizeof(Stmt));
    s->kind = ST_ASSIGN;
    s->line = t0->line;
    s->col  = t0->col;
    s->lhs_ref = parse_reference();
    if (!expect_tt(K_ASSIGN, "'='")) { sync_stmt(); return s; }
    s->rhs_expr = parse_expression();
    if (s->rhs_expr->kind == E_REF) s->assign_shape = 2;
    else if (s->rhs_expr->kind >= E_INT && s->rhs_expr->kind <= E_BOOL) s->assign_shape = 1;
    else s->assign_shape = 0;
    expect_tt(K_SEMICOLON, "';'");
    return s;
}

static Stmt *parse_if(void)
{
    Tok *t0 = cur_tok();
    Stmt *s = xcalloc(1, sizeof(Stmt));
    s->kind = ST_IF;
    s->line = t0->line;
    s->col  = t0->col;

    int cap = 4;
    s->branches = xcalloc((size_t)cap, sizeof(IfBranch));

    /* IF (expr) { ... } */
    expect_tt(K_KW_IF, "IF");
    expect_tt(K_LPAREN, "'('");
    s->branches[0].line = cur_tok()->line;
    s->branches[0].col  = cur_tok()->col;
    s->branches[0].cond = parse_expression();
    expect_tt(K_RPAREN, "')'");
    parse_block_into(&s->branches[0].body);
    s->branch_count = 1;

    while (cur_tt() == K_KW_ELSE) {
        CUR_POS++;
        if (cur_tt() == K_KW_IF) {
            CUR_POS++;
            if (s->branch_count == cap) {
                cap *= 2;
                s->branches = xrealloc(s->branches, (size_t)cap * sizeof(IfBranch));
            }
            IfBranch *br = &s->branches[s->branch_count++];
            memset(br, 0, sizeof(*br));
            expect_tt(K_LPAREN, "'('");
            br->line = cur_tok()->line;
            br->col  = cur_tok()->col;
            br->cond = parse_expression();
            expect_tt(K_RPAREN, "')'");
            parse_block_into(&br->body);
        } else {
            s->has_else = 1;
            parse_block_into(&s->else_body);
            break;
        }
    }
    if (s->branch_count > 1 && !s->has_else) {
        syntax_err(cur_tok(), "expected final ELSE block after ELSE IF");
    }
    return s;
}

static int WHILE_DEPTH = 0;

static Stmt *parse_while(void)
{
    Tok *t0 = cur_tok();
    CUR_POS++;
    Stmt *s = xcalloc(1, sizeof(Stmt));
    s->kind = ST_WHILE;
    s->line = t0->line;
    s->col  = t0->col;
    expect_tt(K_LPAREN, "'('");
    s->while_cond = parse_expression();
    expect_tt(K_RPAREN, "')'");
    int before_w = WHILE_DEPTH;
    WHILE_DEPTH++;
    parse_block_into(&s->while_body);
    /* detect if body contains another WHILE */
    for (int i = 0; i < s->while_body.count; i++) {
        if (s->while_body.items[i]->kind == ST_WHILE) s->is_nested = 1;
    }
    WHILE_DEPTH = before_w;
    return s;
}

static void parse_arm_stmts(StmtList *body)
{
    while (cur_tt() != K_KW_BREAK && cur_tt() != K_KW_CASE &&
           cur_tt() != K_KW_DEFAULT && cur_tt() != K_RBRACE && cur_tt() != K_EOF) {
        int before = CUR_POS;
        Stmt *st = parse_statement();
        stmtlist_push(body, st);
        if (CUR_POS == before && cur_tt() != K_RBRACE) CUR_POS++;
    }
    if (accept_tt(K_KW_BREAK)) {
        expect_tt(K_SEMICOLON, "';' after BREAK");
    } else {
        syntax_err(cur_tok(), "expected BREAK; at end of switch arm");
    }
}

static Stmt *parse_switch(void)
{
    Tok *t0 = cur_tok();
    CUR_POS++;
    Stmt *s = xcalloc(1, sizeof(Stmt));
    s->kind = ST_SWITCH;
    s->line = t0->line;
    s->col  = t0->col;
    expect_tt(K_LPAREN, "'('");
    s->sw_selector = parse_reference();
    expect_tt(K_RPAREN, "')'");
    expect_tt(K_LBRACE, "'{'");

    int cap = 4;
    s->cases = xcalloc((size_t)cap, sizeof(SwitchCase));

    while (cur_tt() == K_KW_CASE) {
        Tok *ct = cur_tok();
        CUR_POS++;
        if (s->case_count == cap) {
            cap *= 2;
            s->cases = xrealloc(s->cases, (size_t)cap * sizeof(SwitchCase));
        }
        SwitchCase *sc = &s->cases[s->case_count++];
        memset(sc, 0, sizeof(*sc));
        sc->line = ct->line;
        sc->col  = ct->col;

        if (accept_tt(K_MINUS)) {
            Tok *nt = cur_tok();
            Expr *lbl = new_expr(E_INT, nt);
            if (expect_tt(K_INTEGER, "integer after '-' in CASE")) {
                lbl->ival = -strtoll(nt->lex, NULL, 10);
            }
            sc->label = lbl;
        } else if (cur_tt() == K_INTEGER || cur_tt() == K_CHAR ||
                   cur_tt() == K_STRING || cur_tt() == K_TRUE || cur_tt() == K_FALSE) {
            sc->label = parse_primary();
        } else {
            syntax_err(cur_tok(), "expected valid CASE label");
            sc->label = new_expr(E_INT, cur_tok());
        }
        expect_tt(K_COLON, "':' after CASE label");
        parse_arm_stmts(&sc->body);
    }

    if (s->case_count == 0) syntax_err(cur_tok(), "expected at least one CASE arm");
    if (accept_tt(K_KW_DEFAULT)) {
        expect_tt(K_COLON, "':' after DEFAULT");
        parse_arm_stmts(&s->default_body);
    } else {
        syntax_err(cur_tok(), "expected DEFAULT arm");
    }
    expect_tt(K_RBRACE, "'}'");
    return s;
}

static Stmt *parse_statement(void)
{
    int tt = cur_tt();
    if (is_type_tok(tt))                        return parse_declaration();
    if (tt == K_KW_INPUT)                       return parse_input();
    if (tt == K_KW_OUTPUT)                      return parse_output();
    if (tt == K_NOISE_SET || tt == K_IDENT)     return parse_assignment();
    if (tt == K_KW_IF)                          return parse_if();
    if (tt == K_KW_WHILE)                       return parse_while();
    if (tt == K_KW_SWITCH)                      return parse_switch();

    syntax_err(cur_tok(), "unexpected token '%s' at start of statement", cur_tok()->lex);
    sync_stmt();
    return NULL;
}

/* ========================================================================== */
/* 5. SEMANTIC SYMBOL TABLE & RUNTIME VALUES                                  */
/* ========================================================================== */

typedef struct Value Value;
struct Value {
    ValType   type;
    ValType   elem_type;
    long long ival;
    double    dval;
    char      cval;
    int       bval;
    char     *sval;
    Value    *arr;
    int       arr_len;
};

typedef struct {
    char   *name;
    ValType type;
    ValType elem_type;     /* for ARRAY */
    int     decl_line;
    int     decl_col;
    int     initialized;   /* static analysis flag */
    int     used;          /* static analysis flag */
    int     rt_init;       /* runtime initialized flag */
    Value   val;
    char   *init_str;      /* formatted initial value */
    int     updates;       /* number of runtime updates */
} Sym;

static Sym *SYMS     = NULL;
static int  SYM_LEN  = 0;
static int  SYM_CAP  = 0;

static Sym *sym_lookup(const char *name)
{
    for (int i = 0; i < SYM_LEN; i++) {
        if (strcmp(SYMS[i].name, name) == 0) return &SYMS[i];
    }
    return NULL;
}

static Sym *sym_declare(const char *name, ValType type, int line, int col)
{
    if (SYM_LEN == SYM_CAP) {
        SYM_CAP = SYM_CAP ? SYM_CAP * 2 : 32;
        SYMS = xrealloc(SYMS, (size_t)SYM_CAP * sizeof(Sym));
    }
    Sym *s = &SYMS[SYM_LEN++];
    memset(s, 0, sizeof(*s));
    s->name = dup_str(name);
    s->type = type;
    s->elem_type = TY_UNKNOWN;
    s->decl_line = line;
    s->decl_col  = col;
    s->init_str  = dup_str("<uninitialized>");
    return s;
}

static void format_value(const Value *v, int is_init, char *buf, size_t n)
{
    if (!is_init) {
        snprintf(buf, n, "<uninitialized>");
        return;
    }
    switch (v->type) {
        case TY_INT:  snprintf(buf, n, "%lld", v->ival); break;
        case TY_DEC:  snprintf(buf, n, "%.6g", v->dval); break;
        case TY_CHAR: snprintf(buf, n, "'%c'", v->cval); break;
        case TY_BOOL: snprintf(buf, n, "%s", v->bval ? "TRUE" : "FALSE"); break;
        case TY_STR:  snprintf(buf, n, "\"%s\"", v->sval ? v->sval : ""); break;
        case TY_ARRAY: {
            size_t pos = 0;
            pos += (size_t)snprintf(buf + pos, n - pos, "[");
            for (int i = 0; i < v->arr_len && pos + 8 < n; i++) {
                char elem[64];
                format_value(&v->arr[i], 1, elem, sizeof(elem));
                pos += (size_t)snprintf(buf + pos, n - pos, "%s%s", i ? ", " : "", elem);
            }
            snprintf(buf + pos, n - pos, "]");
            break;
        }
        default: snprintf(buf, n, "<error>"); break;
    }
}

/* ========================================================================== */
/* 6. PASS 2: STRONGLY-TYPED SEMANTIC ANALYZER (S01-S45)                      */
/* ========================================================================== */

static int is_const_zero(const Expr *e)
{
    if (!e) return 0;
    if (e->kind == E_INT && e->ival == 0) return 1;
    if (e->kind == E_DEC && e->dval == 0.0) return 1;
    if (e->kind == E_UNARY && e->op == K_MINUS) return is_const_zero(e->left);
    return 0;
}

static ValType analyze_expr(Expr *e, int is_lhs_target)
{
    if (!e) return TY_ERR;

    switch (e->kind) {
        case E_INT:  e->sem_type = TY_INT;  return TY_INT;
        case E_DEC:  e->sem_type = TY_DEC;  return TY_DEC;
        case E_CHAR: e->sem_type = TY_CHAR; return TY_CHAR;
        case E_STR:  e->sem_type = TY_STR;  return TY_STR;
        case E_BOOL: e->sem_type = TY_BOOL; return TY_BOOL;

        case E_REF: {
            Sym *sym = sym_lookup(e->sval);
            if (!sym) {
                sem_err(e->line, e->col, "Variable Not Declared",
                        "'%s' is used before declaration", e->sval);
                e->sem_type = TY_ERR;
                return TY_ERR;
            }
            if (e->index) {
                ValType idx_t = analyze_expr(e->index, 0);
                if (idx_t != TY_ERR && idx_t != TY_INT) {
                    sem_err(e->index->line, e->index->col, "Data Type Mismatch",
                            "array index for '%s' must be INTEGER, got %s",
                            e->sval, type_name(idx_t));
                }
                if (sym->type != TY_ARRAY) {
                    sem_err(e->line, e->col, "Invalid Array Indexing",
                            "'%s' is of type %s and cannot be indexed as an ARRAY",
                            e->sval, type_name(sym->type));
                    e->sem_type = TY_ERR;
                    return TY_ERR;
                }
                sym->used = 1;
                if (!sym->initialized) {
                    sem_err(e->line, e->col, "Uninitialized Variable",
                            "array '%s' is indexed before initialization", e->sval);
                }
                e->sem_type = (sym->elem_type != TY_UNKNOWN) ? sym->elem_type : TY_INT;
                return e->sem_type;
            } else {
                if (!is_lhs_target) {
                    sym->used = 1;
                    if (!sym->initialized) {
                        sem_err(e->line, e->col, "Uninitialized Variable",
                                "variable '%s' is read before being initialized", e->sval);
                    }
                }
                e->sem_type = sym->type;
                e->sem_elem_type = sym->elem_type;
                return sym->type;
            }
        }

        case E_ARRAY_LIT: {
            ValType elem_t = TY_UNKNOWN;
            for (int i = 0; i < e->item_count; i++) {
                ValType it = analyze_expr(e->items[i], 0);
                if (it == TY_ERR) continue;
                if (elem_t == TY_UNKNOWN) {
                    elem_t = it;
                } else if (it != elem_t) {
                    sem_err(e->items[i]->line, e->items[i]->col, "Data Type Mismatch",
                            "array literal elements must have uniform type (%s expected, got %s)",
                            type_name(elem_t), type_name(it));
                }
            }
            e->sem_type = TY_ARRAY;
            e->sem_elem_type = elem_t;
            return TY_ARRAY;
        }

        case E_UNARY: {
            ValType lt = analyze_expr(e->left, 0);
            if (lt == TY_ERR) { e->sem_type = TY_ERR; return TY_ERR; }
            if (e->op == K_MINUS) {
                if (lt != TY_INT && lt != TY_DEC) {
                    sem_err(e->line, e->col, "Data Type Mismatch",
                            "unary '-' requires INTEGER or DECIMAL operand, got %s", type_name(lt));
                    e->sem_type = TY_ERR;
                    return TY_ERR;
                }
                e->sem_type = lt;
                return lt;
            }
            if (e->op == K_NOT) {
                if (lt != TY_BOOL) {
                    sem_err(e->line, e->col, "Data Type Mismatch",
                            "logical NOT requires BOOLEAN operand, got %s", type_name(lt));
                    e->sem_type = TY_ERR;
                    return TY_ERR;
                }
                e->sem_type = TY_BOOL;
                return TY_BOOL;
            }
            e->sem_type = TY_ERR;
            return TY_ERR;
        }

        case E_BINARY: {
            ValType lt = analyze_expr(e->left, 0);
            ValType rt = analyze_expr(e->right, 0);
            if (lt == TY_ERR || rt == TY_ERR) { e->sem_type = TY_ERR; return TY_ERR; }

            /* Logical AND / OR */
            if (e->op == K_AND || e->op == K_OR) {
                if (lt != TY_BOOL || rt != TY_BOOL) {
                    sem_err(e->line, e->col, "Data Type Mismatch",
                            "logical operator '%s' requires BOOLEAN operands, got %s and %s",
                            e->op == K_AND ? "AND" : "OR", type_name(lt), type_name(rt));
                    e->sem_type = TY_ERR;
                    return TY_ERR;
                }
                e->sem_type = TY_BOOL;
                return TY_BOOL;
            }

            /* Equality == / != */
            if (e->op == K_EQ || e->op == K_NEQ) {
                if (lt != rt) {
                    sem_err(e->line, e->col, "Data Type Mismatch",
                            "cannot compare %s and %s with '%s' (strongly typed)",
                            type_name(lt), type_name(rt), e->op == K_EQ ? "==" : "!=");
                    e->sem_type = TY_ERR;
                    return TY_ERR;
                }
                e->sem_type = TY_BOOL;
                return TY_BOOL;
            }

            /* Relational <, <=, >, >= */
            if (e->op == K_LT || e->op == K_LE || e->op == K_GT || e->op == K_GE) {
                if ((lt != TY_INT && lt != TY_DEC) || lt != rt) {
                    sem_err(e->line, e->col, "Data Type Mismatch",
                            "relational comparison requires matching numeric operands, got %s and %s",
                            type_name(lt), type_name(rt));
                    e->sem_type = TY_ERR;
                    return TY_ERR;
                }
                e->sem_type = TY_BOOL;
                return TY_BOOL;
            }

            /* Integer division DIV and modulo % */
            if (e->op == K_DIV || e->op == K_PERCENT) {
                if (lt != TY_INT || rt != TY_INT) {
                    sem_err(e->line, e->col, "Data Type Mismatch",
                            "operator '%s' requires INTEGER operands, got %s and %s",
                            e->op == K_DIV ? "DIV" : "%", type_name(lt), type_name(rt));
                    e->sem_type = TY_ERR;
                    return TY_ERR;
                }
                if (is_const_zero(e->right)) {
                    sem_err(e->line, e->col, "Division by Zero",
                            "constant zero divisor in '%s' expression",
                            e->op == K_DIV ? "DIV" : "%");
                }
                e->sem_type = TY_INT;
                return TY_INT;
            }

            /* Real division / -> always yields DECIMAL per LAlgo Spec Section 2.4 */
            if (e->op == K_SLASH) {
                if ((lt != TY_INT && lt != TY_DEC) || lt != rt) {
                    sem_err(e->line, e->col, "Data Type Mismatch",
                            "operator '/' requires matching numeric operands, got %s and %s",
                            type_name(lt), type_name(rt));
                    e->sem_type = TY_ERR;
                    return TY_ERR;
                }
                if (is_const_zero(e->right)) {
                    sem_err(e->line, e->col, "Division by Zero",
                            "constant zero divisor in '/' expression");
                }
                e->sem_type = TY_DEC;
                return TY_DEC;
            }

            /* Arithmetic +, -, *, ^ */
            if ((lt != TY_INT && lt != TY_DEC) || lt != rt) {
                sem_err(e->line, e->col, "Data Type Mismatch",
                        "arithmetic operator requires matching numeric operands, got %s and %s (strongly typed)",
                        type_name(lt), type_name(rt));
                e->sem_type = TY_ERR;
                return TY_ERR;
            }
            e->sem_type = lt;
            return lt;
        }
    }
    return TY_ERR;
}

static void analyze_stmtlist(const StmtList *list);

static int case_labels_equal(const Expr *a, const Expr *b)
{
    if (!a || !b || a->kind != b->kind) return 0;
    switch (a->kind) {
        case E_INT:  return a->ival == b->ival;
        case E_CHAR: return a->cval == b->cval;
        case E_BOOL: return a->bval == b->bval;
        case E_STR:  return strcmp(a->sval, b->sval) == 0;
        default:     return 0;
    }
}

static void analyze_stmt(Stmt *s)
{
    if (!s) return;

    switch (s->kind) {
        case ST_DECL_ONE:
        case ST_DECL_LIST: {
            log_rule(s->line, s->kind == ST_DECL_ONE ? "S14 DeclareOne" : "S15 DeclareList",
                     "bind identifier(s) with declared type, reject redeclaration");
            for (int i = 0; i < s->name_count; i++) {
                Sym *existing = sym_lookup(s->names[i]);
                if (existing) {
                    sem_err(s->name_lines[i], s->name_cols[i], "Multiple Declaration",
                            "'%s' already declared as %s on line %d (cannot redeclare as %s)",
                            s->names[i], type_name(existing->type), existing->decl_line,
                            type_name(s->decl_type));
                } else {
                    sym_declare(s->names[i], s->decl_type, s->name_lines[i], s->name_cols[i]);
                }
            }
            break;
        }

        case ST_DECL_INIT: {
            log_rule(s->line, "S16 DeclareInit",
                     "bind identifier, verify initializer type matches declared type");
            ValType rhs_t = analyze_expr(s->init_expr, 0);
            Sym *existing = sym_lookup(s->names[0]);
            if (existing) {
                sem_err(s->name_lines[0], s->name_cols[0], "Multiple Declaration",
                        "'%s' already declared as %s on line %d (cannot redeclare as %s)",
                        s->names[0], type_name(existing->type), existing->decl_line,
                        type_name(s->decl_type));
                break;
            }
            Sym *sym = sym_declare(s->names[0], s->decl_type, s->name_lines[0], s->name_cols[0]);
            if (rhs_t != TY_ERR) {
                if (rhs_t != s->decl_type) {
                    sem_err(s->line, s->col, "Data Type Mismatch",
                            "cannot initialize %s variable '%s' with %s value (strongly typed)",
                            type_name(s->decl_type), s->names[0], type_name(rhs_t));
                } else {
                    sym->initialized = 1;
                    if (s->decl_type == TY_ARRAY) {
                        sym->elem_type = s->init_expr->sem_elem_type;
                    }
                }
            }
            break;
        }

        case ST_INPUT: {
            log_rule(s->line, "S04 InputStmt",
                     "verify target variable is declared and scalar; mark initialized");
            Sym *sym = sym_lookup(s->in_name);
            if (!sym) {
                sem_err(s->in_line, s->in_col, "Variable Not Declared",
                        "INPUT target '%s' is not declared", s->in_name);
            } else if (sym->type == TY_ARRAY) {
                sem_err(s->in_line, s->in_col, "Data Type Mismatch",
                        "cannot INPUT directly into ARRAY variable '%s'", s->in_name);
            } else {
                sym->initialized = 1;
                sym->used = 1;
            }
            break;
        }

        case ST_OUTPUT: {
            log_rule(s->line,
                     s->out_form == 1 ? "S06 OutputText" :
                     s->out_form == 2 ? "S07 OutputValue" : "S08 OutputMixed",
                     "verify any referenced variable is declared and initialized");
            if (s->out_ref) {
                analyze_expr(s->out_ref, 0);
            }
            break;
        }

        case ST_ASSIGN: {
            log_rule(s->line,
                     s->assign_shape == 2 ? "S10 AssignVariable" :
                     s->assign_shape == 1 ? "S11 AssignConstant" : "S12 AssignExpression",
                     "verify LHS declared and RHS type strictly matches LHS type");
            ValType rhs_t = analyze_expr(s->rhs_expr, 0);
            ValType lhs_t = analyze_expr(s->lhs_ref, 1);
            if (lhs_t != TY_ERR && rhs_t != TY_ERR) {
                if (lhs_t != rhs_t) {
                    sem_err(s->line, s->col, "Data Type Mismatch",
                            "cannot assign %s expression to %s target '%s' (strongly typed)",
                            type_name(rhs_t), type_name(lhs_t), s->lhs_ref->sval);
                } else {
                    Sym *sym = sym_lookup(s->lhs_ref->sval);
                    if (sym) {
                        sym->initialized = 1;
                        sym->used = 1;
                        if (sym->type == TY_ARRAY && !s->lhs_ref->index &&
                            s->rhs_expr->sem_elem_type != TY_UNKNOWN) {
                            sym->elem_type = s->rhs_expr->sem_elem_type;
                        }
                    }
                }
            }
            break;
        }

        case ST_IF: {
            log_rule(s->line,
                     s->branch_count == 1 && !s->has_else ? "S20 IfOnly" :
                     s->branch_count == 1 ? "S21 IfElse" : "S22 IfChain",
                     "verify IF/ELSE IF condition(s) evaluate to BOOLEAN");
            for (int i = 0; i < s->branch_count; i++) {
                ValType ct = analyze_expr(s->branches[i].cond, 0);
                if (ct != TY_ERR && ct != TY_BOOL) {
                    sem_err(s->branches[i].line, s->branches[i].col, "Data Type Mismatch",
                            "IF condition must be BOOLEAN, got %s", type_name(ct));
                }
                analyze_stmtlist(&s->branches[i].body);
            }
            if (s->has_else) {
                analyze_stmtlist(&s->else_body);
            }
            break;
        }

        case ST_WHILE: {
            log_rule(s->line, s->is_nested ? "S27 NestedWhile" : "S26 PlainWhile",
                     "verify WHILE condition evaluates to BOOLEAN");
            ValType ct = analyze_expr(s->while_cond, 0);
            if (ct != TY_ERR && ct != TY_BOOL) {
                sem_err(s->while_cond->line, s->while_cond->col, "Data Type Mismatch",
                        "WHILE condition must be BOOLEAN, got %s", type_name(ct));
            }
            analyze_stmtlist(&s->while_body);
            break;
        }

        case ST_SWITCH: {
            log_rule(s->line, "S42 SwitchStmt",
                     "verify selector type, CASE label type match, and CASE uniqueness");
            ValType sel_t = analyze_expr(s->sw_selector, 0);
            if (sel_t == TY_DEC || sel_t == TY_ARRAY) {
                sem_err(s->sw_selector->line, s->sw_selector->col, "Invalid SWITCH Selector",
                        "SWITCH selector cannot be %s (expected INTEGER, CHARACTER, STRING, or BOOLEAN)",
                        type_name(sel_t));
            }
            for (int i = 0; i < s->case_count; i++) {
                ValType lt = analyze_expr(s->cases[i].label, 0);
                if (sel_t != TY_ERR && sel_t != TY_DEC && sel_t != TY_ARRAY &&
                    lt != TY_ERR && lt != sel_t) {
                    sem_err(s->cases[i].line, s->cases[i].col, "Data Type Mismatch",
                            "CASE label type %s does not match SWITCH selector type %s",
                            type_name(lt), type_name(sel_t));
                }
                for (int j = 0; j < i; j++) {
                    if (case_labels_equal(s->cases[j].label, s->cases[i].label)) {
                        sem_err(s->cases[i].line, s->cases[i].col, "Duplicate CASE Label",
                                "duplicate CASE label (already defined on line %d)",
                                s->cases[j].line);
                        break;
                    }
                }
                analyze_stmtlist(&s->cases[i].body);
            }
            analyze_stmtlist(&s->default_body);
            break;
        }
    }
}

static void analyze_stmtlist(const StmtList *list)
{
    for (int i = 0; i < list->count; i++) {
        analyze_stmt(list->items[i]);
    }
}

static void check_unused_variables(void)
{
    for (int i = 0; i < SYM_LEN; i++) {
        if (!SYMS[i].used) {
            sem_warn(SYMS[i].decl_line, SYMS[i].decl_col,
                     "Variable '%s' (%s) declared but not used",
                     SYMS[i].name, type_name(SYMS[i].type));
        }
    }
}

/* ========================================================================== */
/* 7. PASS 3: INTERPRETER & SYMBOL TABLE VALUE UPDATES (Criterion 11)         */
/* ========================================================================== */

#define MAX_LOOP_ITERS 100000

static Value val_clone(const Value *v)
{
    Value out = *v;
    if (v->type == TY_STR && v->sval) {
        out.sval = dup_str(v->sval);
    } else if (v->type == TY_ARRAY && v->arr_len > 0) {
        out.arr = xcalloc((size_t)v->arr_len, sizeof(Value));
        for (int i = 0; i < v->arr_len; i++) {
            out.arr[i] = val_clone(&v->arr[i]);
        }
    }
    return out;
}

static Value eval_expr(const Expr *e)
{
    Value v;
    memset(&v, 0, sizeof(v));
    if (!e || RUNTIME_ERRORS > 0) { v.type = TY_ERR; return v; }

    switch (e->kind) {
        case E_INT:  v.type = TY_INT;  v.ival = e->ival; return v;
        case E_DEC:  v.type = TY_DEC;  v.dval = e->dval; return v;
        case E_CHAR: v.type = TY_CHAR; v.cval = e->cval; return v;
        case E_BOOL: v.type = TY_BOOL; v.bval = e->bval; return v;
        case E_STR:  v.type = TY_STR;  v.sval = dup_str(e->sval); return v;

        case E_ARRAY_LIT: {
            v.type = TY_ARRAY;
            v.elem_type = e->sem_elem_type;
            v.arr_len = e->item_count;
            if (e->item_count > 0) {
                v.arr = xcalloc((size_t)e->item_count, sizeof(Value));
                for (int i = 0; i < e->item_count; i++) {
                    v.arr[i] = eval_expr(e->items[i]);
                }
            }
            return v;
        }

        case E_REF: {
            Sym *sym = sym_lookup(e->sval);
            if (!sym || !sym->rt_init) {
                runtime_err(e->line, e->col, "Uninitialized Variable",
                            "'%s' has no runtime value", e->sval);
                v.type = TY_ERR;
                return v;
            }
            if (e->index) {
                Value iv = eval_expr(e->index);
                if (iv.type != TY_INT) { v.type = TY_ERR; return v; }
                if (iv.ival < 0 || iv.ival >= sym->val.arr_len) {
                    runtime_err(e->index->line, e->index->col, "Array Index Out of Bounds",
                                "index %lld out of range [0..%d] for '%s'",
                                iv.ival, sym->val.arr_len - 1, sym->name);
                    v.type = TY_ERR;
                    return v;
                }
                return val_clone(&sym->val.arr[iv.ival]);
            }
            return val_clone(&sym->val);
        }

        case E_UNARY: {
            Value lv = eval_expr(e->left);
            if (lv.type == TY_ERR) return lv;
            if (e->op == K_MINUS) {
                if (lv.type == TY_INT) { lv.ival = -lv.ival; return lv; }
                if (lv.type == TY_DEC) { lv.dval = -lv.dval; return lv; }
            }
            if (e->op == K_NOT) {
                lv.bval = !lv.bval;
                return lv;
            }
            v.type = TY_ERR;
            return v;
        }

        case E_BINARY: {
            if (e->op == K_AND) {
                Value lv = eval_expr(e->left);
                if (lv.type == TY_ERR) return lv;
                if (!lv.bval) { v.type = TY_BOOL; v.bval = 0; return v; }
                return eval_expr(e->right);
            }
            if (e->op == K_OR) {
                Value lv = eval_expr(e->left);
                if (lv.type == TY_ERR) return lv;
                if (lv.bval) { v.type = TY_BOOL; v.bval = 1; return v; }
                return eval_expr(e->right);
            }

            Value lv = eval_expr(e->left);
            Value rv = eval_expr(e->right);
            if (lv.type == TY_ERR || rv.type == TY_ERR) { v.type = TY_ERR; return v; }

            if (e->op == K_EQ || e->op == K_NEQ) {
                int eq = 0;
                if (lv.type == TY_INT)  eq = (lv.ival == rv.ival);
                else if (lv.type == TY_DEC)  eq = (lv.dval == rv.dval);
                else if (lv.type == TY_CHAR) eq = (lv.cval == rv.cval);
                else if (lv.type == TY_BOOL) eq = (lv.bval == rv.bval);
                else if (lv.type == TY_STR)  eq = (strcmp(lv.sval, rv.sval) == 0);
                v.type = TY_BOOL;
                v.bval = (e->op == K_EQ) ? eq : !eq;
                return v;
            }

            if (e->op == K_LT || e->op == K_LE || e->op == K_GT || e->op == K_GE) {
                double a = (lv.type == TY_INT) ? (double)lv.ival : lv.dval;
                double b = (rv.type == TY_INT) ? (double)rv.ival : rv.dval;
                v.type = TY_BOOL;
                if (e->op == K_LT) v.bval = (a < b);
                if (e->op == K_LE) v.bval = (a <= b);
                if (e->op == K_GT) v.bval = (a > b);
                if (e->op == K_GE) v.bval = (a >= b);
                return v;
            }

            if (e->op == K_DIV || e->op == K_PERCENT) {
                if (rv.ival == 0) {
                    runtime_err(e->line, e->col, "Division by Zero",
                                "runtime division/modulo by zero");
                    v.type = TY_ERR;
                    return v;
                }
                v.type = TY_INT;
                v.ival = (e->op == K_DIV) ? (lv.ival / rv.ival) : (lv.ival % rv.ival);
                return v;
            }

            if (e->op == K_SLASH) {
                double a = (lv.type == TY_INT) ? (double)lv.ival : lv.dval;
                double b = (rv.type == TY_INT) ? (double)rv.ival : rv.dval;
                if (b == 0.0) {
                    runtime_err(e->line, e->col, "Division by Zero",
                                "runtime division by zero");
                    v.type = TY_ERR;
                    return v;
                }
                v.type = TY_DEC;
                v.dval = a / b;
                return v;
            }

            if (lv.type == TY_INT) {
                v.type = TY_INT;
                if (e->op == K_PLUS)  v.ival = lv.ival + rv.ival;
                if (e->op == K_MINUS) v.ival = lv.ival - rv.ival;
                if (e->op == K_STAR)  v.ival = lv.ival * rv.ival;
                if (e->op == K_CARET) v.ival = (long long)llround(pow((double)lv.ival, (double)rv.ival));
                return v;
            } else {
                v.type = TY_DEC;
                if (e->op == K_PLUS)  v.dval = lv.dval + rv.dval;
                if (e->op == K_MINUS) v.dval = lv.dval - rv.dval;
                if (e->op == K_STAR)  v.dval = lv.dval * rv.dval;
                if (e->op == K_CARET) v.dval = pow(lv.dval, rv.dval);
                return v;
            }
        }
    }
    v.type = TY_ERR;
    return v;
}

static void sym_record_update(Sym *sym, const Value *new_v, int line)
{
    char old_buf[128], new_buf[128];
    format_value(&sym->val, sym->rt_init, old_buf, sizeof(old_buf));
    format_value(new_v, 1, new_buf, sizeof(new_buf));

    if (!sym->rt_init) {
        free(sym->init_str);
        sym->init_str = dup_str(new_buf);
    }
    sym->val = val_clone(new_v);
    sym->rt_init = 1;
    sym->updates++;

    if (VERBOSE) {
        printf("  [symtab line %-3d] %s: %s -> %s\n", line, sym->name, old_buf, new_buf);
    }
}

static int parse_runtime_input(const char *raw, ValType expected, Value *out)
{
    char buf[512];
    size_t len = strlen(raw);
    while (len > 0 && (raw[len - 1] == '\n' || raw[len - 1] == '\r')) len--;
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, raw, len);
    buf[len] = '\0';

    memset(out, 0, sizeof(*out));
    out->type = expected;

    if (expected == TY_STR) {
        out->sval = dup_str(buf);
        return 1;
    }
    if (expected == TY_CHAR) {
        if (len != 1) return 0;
        out->cval = buf[0];
        return 1;
    }
    if (expected == TY_BOOL) {
        if (strcmp(buf, "TRUE") == 0)  { out->bval = 1; return 1; }
        if (strcmp(buf, "FALSE") == 0) { out->bval = 0; return 1; }
        return 0;
    }
    if (expected == TY_INT) {
        char *end = NULL;
        if (len == 0) return 0;
        errno = 0;
        long long v = strtoll(buf, &end, 10);
        if (errno != 0 || !end || *end != '\0') return 0;
        out->ival = v;
        return 1;
    }
    if (expected == TY_DEC) {
        char *end = NULL;
        if (len == 0 || !strchr(buf, '.')) return 0;
        errno = 0;
        double d = strtod(buf, &end);
        if (errno != 0 || !end || *end != '\0') return 0;
        out->dval = d;
        return 1;
    }
    return 0;
}

static void exec_stmtlist(const StmtList *list);

static void exec_stmt(const Stmt *s)
{
    if (!s || RUNTIME_ERRORS > 0) return;

    switch (s->kind) {
        case ST_DECL_ONE:
        case ST_DECL_LIST:
            break;

        case ST_DECL_INIT: {
            Sym *sym = sym_lookup(s->names[0]);
            Value v = eval_expr(s->init_expr);
            if (v.type != TY_ERR && sym) {
                sym_record_update(sym, &v, s->line);
            }
            break;
        }

        case ST_INPUT: {
            Sym *sym = sym_lookup(s->in_name);
            char line[512];
            if (!sym) break;
            printf("INPUT %s (%s): ", sym->name, type_name(sym->type));
            fflush(stdout);
            if (!fgets(line, (int)sizeof(line), stdin)) {
                runtime_err(s->line, s->col, "Input EOF",
                            "unexpected end of input while reading '%s'", sym->name);
                break;
            }
            Value v;
            if (!parse_runtime_input(line, sym->type, &v)) {
                size_t n = strlen(line);
                while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = '\0';
                runtime_err(s->line, s->col, "Data Type Mismatch",
                            "INPUT for %s variable '%s' received incompatible value '%s'",
                            type_name(sym->type), sym->name, line);
                break;
            }
            sym_record_update(sym, &v, s->line);
            break;
        }

        case ST_OUTPUT: {
            if (s->out_form == 1) {
                printf("%s\n", s->out_text);
            } else {
                Value v = eval_expr(s->out_ref);
                if (v.type == TY_ERR) break;
                char buf[256];
                if (v.type == TY_STR) snprintf(buf, sizeof(buf), "%s", v.sval ? v.sval : "");
                else if (v.type == TY_CHAR) snprintf(buf, sizeof(buf), "%c", v.cval);
                else format_value(&v, 1, buf, sizeof(buf));
                if (s->out_form == 2) printf("%s\n", buf);
                else printf("%s%s\n", s->out_text, buf);
            }
            break;
        }

        case ST_ASSIGN: {
            Sym *sym = sym_lookup(s->lhs_ref->sval);
            Value rhs = eval_expr(s->rhs_expr);
            if (!sym || rhs.type == TY_ERR) break;
            if (s->lhs_ref->index) {
                Value iv = eval_expr(s->lhs_ref->index);
                if (iv.type != TY_INT) break;
                if (iv.ival < 0 || iv.ival >= sym->val.arr_len) {
                    runtime_err(s->lhs_ref->index->line, s->lhs_ref->index->col,
                                "Array Index Out of Bounds",
                                "index %lld out of range [0..%d] for '%s'",
                                iv.ival, sym->val.arr_len - 1, sym->name);
                    break;
                }
                Value updated = val_clone(&sym->val);
                updated.arr[iv.ival] = val_clone(&rhs);
                sym_record_update(sym, &updated, s->line);
            } else {
                sym_record_update(sym, &rhs, s->line);
            }
            break;
        }

        case ST_IF: {
            for (int i = 0; i < s->branch_count; i++) {
                Value cond = eval_expr(s->branches[i].cond);
                if (cond.type == TY_ERR) return;
                if (cond.bval) {
                    exec_stmtlist(&s->branches[i].body);
                    return;
                }
            }
            if (s->has_else) {
                exec_stmtlist(&s->else_body);
            }
            break;
        }

        case ST_WHILE: {
            int iters = 0;
            while (RUNTIME_ERRORS == 0) {
                Value cond = eval_expr(s->while_cond);
                if (cond.type == TY_ERR || !cond.bval) break;
                if (++iters > MAX_LOOP_ITERS) {
                    runtime_err(s->line, s->col, "Infinite Loop Guard",
                                "WHILE loop exceeded %d iterations", MAX_LOOP_ITERS);
                    break;
                }
                exec_stmtlist(&s->while_body);
            }
            break;
        }

        case ST_SWITCH: {
            Value sel = eval_expr(s->sw_selector);
            if (sel.type == TY_ERR) break;
            int matched = 0;
            for (int i = 0; i < s->case_count; i++) {
                Value lbl = eval_expr(s->cases[i].label);
                int eq = 0;
                if (sel.type == TY_INT)  eq = (sel.ival == lbl.ival);
                else if (sel.type == TY_CHAR) eq = (sel.cval == lbl.cval);
                else if (sel.type == TY_BOOL) eq = (sel.bval == lbl.bval);
                else if (sel.type == TY_STR)  eq = (strcmp(sel.sval, lbl.sval) == 0);
                if (eq) {
                    exec_stmtlist(&s->cases[i].body);
                    matched = 1;
                    break;
                }
            }
            if (!matched) {
                exec_stmtlist(&s->default_body);
            }
            break;
        }
    }
}

static void exec_stmtlist(const StmtList *list)
{
    for (int i = 0; i < list->count && RUNTIME_ERRORS == 0; i++) {
        exec_stmt(list->items[i]);
    }
}

static void print_and_write_semantic_symtab(const char *out_path)
{
    FILE *fout = fopen(out_path, "w");
    char final_buf[160];

    printf("\n=== SEMANTIC SYMBOL TABLE (Value Changes) ===\n");
    printf("%-4s %-16s %-10s %-5s %-5s %-5s %-18s %-18s %s\n",
           "No.", "Identifier", "Type", "Line", "Init", "Used",
           "Initial Value", "Final Value", "Updates");
    printf("---  ----------       ----       ----  ----  ----  -------------      -----------        -------\n");

    if (fout) {
        fprintf(fout, "SEMANTIC SYMBOL TABLE\n\n");
        fprintf(fout, "%-4s %-16s %-10s %-5s %-5s %-5s %-18s %-18s %s\n",
                "No.", "Identifier", "Type", "Line", "Init", "Used",
                "Initial Value", "Final Value", "Updates");
        fprintf(fout, "---  ----------       ----       ----  ----  ----  -------------      -----------        -------\n");
    }

    for (int i = 0; i < SYM_LEN; i++) {
        format_value(&SYMS[i].val, SYMS[i].rt_init, final_buf, sizeof(final_buf));
        printf("%-4d %-16s %-10s %-5d %-5s %-5s %-18s %-18s %d\n",
               i + 1, SYMS[i].name, type_name(SYMS[i].type), SYMS[i].decl_line,
               SYMS[i].initialized ? "YES" : "NO",
               SYMS[i].used ? "YES" : "NO",
               SYMS[i].init_str, final_buf, SYMS[i].updates);
        if (fout) {
            fprintf(fout, "%-4d %-16s %-10s %-5d %-5s %-5s %-18s %-18s %d\n",
                    i + 1, SYMS[i].name, type_name(SYMS[i].type), SYMS[i].decl_line,
                    SYMS[i].initialized ? "YES" : "NO",
                    SYMS[i].used ? "YES" : "NO",
                    SYMS[i].init_str, final_buf, SYMS[i].updates);
        }
    }

    if (fout) {
        fprintf(fout, "\nTotal variables: %d\n", SYM_LEN);
        fclose(fout);
        printf("Saved semantic symbol table to: %s\n", out_path);
    }
}

/* ========================================================================== */
/* 8. MAIN                                                                    */
/* ========================================================================== */

int main(int argc, char **argv)
{
    const char *path = "Symbol Table.txt";
    int check_only = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            VERBOSE = 1;
        } else if (strcmp(argv[i], "--check-only") == 0) {
            check_only = 1;
        } else {
            path = argv[i];
        }
    }

    if (!load_symbol_table(path)) return 2;

    printf("=== LAlgo SEMANTIC ANALYZER & INTERPRETER (Strongly Typed) ===\n");
    printf("Reading tokens from: %s\n\n", path);

    /* Pass 1: Parse program into AST */
    StmtList program = { NULL, 0, 0 };
    while (cur_tt() != K_EOF) {
        int before = CUR_POS;
        Stmt *s = parse_statement();
        stmtlist_push(&program, s);
        if (CUR_POS == before && cur_tt() != K_EOF) CUR_POS++;
    }

    if (SYNTAX_ERRORS > 0) {
        printf("\n=== RESULT: %d syntax error(s); semantic analysis skipped ===\n", SYNTAX_ERRORS);
        return 1;
    }

    /* Pass 2: Semantic Analysis */
    printf("--- Phase 1: Semantic Analysis ---\n");
    analyze_stmtlist(&program);
    check_unused_variables();
    printf("Semantic summary: %d error(s), %d warning(s)\n",
           SEMANTIC_ERRORS, SEMANTIC_WARNS);

    /* Pass 3: Interpreter (if clean) */
    if (SEMANTIC_ERRORS == 0 && !check_only) {
        printf("\n--- Phase 2: Interpreter Execution ---\n");
        exec_stmtlist(&program);
        printf("--- End of Program Output (%d runtime error(s)) ---\n", RUNTIME_ERRORS);
    } else if (SEMANTIC_ERRORS > 0) {
        printf("\nExecution skipped due to semantic error(s).\n");
    }

    print_and_write_semantic_symtab("Semantic Symbol Table.txt");

    return (SYNTAX_ERRORS > 0 || SEMANTIC_ERRORS > 0 || RUNTIME_ERRORS > 0) ? 1 : 0;
}
