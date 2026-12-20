/*
 * cells is a small spreadsheet in strict C89.
 */

/*
 * MIT No Attribution
 *
 * Copyright 2026 hinamihere
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ====================================================================== */
/* ENGINE                                                                 */
/* ====================================================================== */

#define MAX_ROWS  1024
#define MAX_COLS  512   /* the columns are named A to SR */
#define MAX_SRC   1024  /* longest cell input read from a file or the prompt */
#define MAX_DEPTH 1000  /* deepest nesting allowed, so the stack cannot overflow */

typedef enum {
    CELL_EMPTY,
    CELL_NUMBER,
    CELL_TEXT,
    CELL_FORMULA
} cell_type;

enum {
    ERR_NONE,
    ERR_DIV0,
    ERR_REF,
    ERR_VALUE,
    ERR_CYCLE,
    ERR_PARSE,
    ERR_DEPTH
};

typedef struct {
    double value;   /* the number, or the result of the formula */
    char *src;      /* what the user typed, or NULL when the cell is empty */
    cell_type type;
    int err;        /* ERR_* code of the formula result */
    int state;      /* formula evaluation: 0 = not done, 1 = running, 2 = done */
} Cell;

typedef struct {
    const char *p;  /* the current position in the formula text */
    int err;        /* the first error found, or ERR_NONE */
} Parser;

static Cell grid[MAX_ROWS][MAX_COLS];
static int used_rows;           /* only rows 0 to used_rows - 1 can hold data */
static int used_cols;           /* only columns 0 to used_cols - 1 can hold data */
static int recalc_suspended;    /* set to 1 while a file is loading */
static int depth;               /* how deeply evaluation is nested right now */

static void recalc_all(void);
static double parse_expr(Parser *ps);

/* ---- small helpers --------------------------------------------------- */

static char *dup_str(const char *s)
{
    char *copy = (char *)malloc(strlen(s) + 1);
    if (copy)
        strcpy(copy, s);
    return copy;
}

static int ci_equal(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static const char *err_name(int err)
{
    switch (err) {
    case ERR_DIV0:  return "#DIV/0!";
    case ERR_REF:   return "#REF!";
    case ERR_VALUE: return "#VALUE!";
    case ERR_CYCLE: return "#CYCLE!";
    case ERR_PARSE: return "#PARSE!";
    case ERR_DEPTH: return "#DEPTH!";
    default:        return "";
    }
}

/* Write the letters of a column into buf. Column 0 is A. buf holds 3 chars. */
static void col_name(int col, char *buf)
{
    if (col < 26) {
        buf[0] = (char)('A' + col);
        buf[1] = '\0';
    } else {
        buf[0] = (char)('A' + col / 26 - 1);
        buf[1] = (char)('A' + col % 26);
        buf[2] = '\0';
    }
}

/*
 * Read a cell reference such as "B12" at *pp.
 * Returns 0 if the text is not a reference. *pp does not move.
 * Returns 1 if the reference is valid. row and col are set, counted from 0,
 * and *pp moves past the reference.
 * Returns -1 if the reference names a cell outside the grid. *pp moves past
 * the reference.
 */
static int parse_ref(const char **pp, int *row, int *col)
{
    const char *p = *pp;
    long c = 0;
    long r = 0;

    if (!isalpha((unsigned char)*p))
        return 0;
    while (isalpha((unsigned char)*p)) {
        if (c <= MAX_COLS)
            c = c * 26 + (toupper((unsigned char)*p) - 'A' + 1);
        p++;
    }
    if (!isdigit((unsigned char)*p))
        return 0;
    while (isdigit((unsigned char)*p)) {
        if (r <= MAX_ROWS)
            r = r * 10 + (*p - '0');
        p++;
    }
    *pp = p;
    if (c > MAX_COLS || r < 1 || r > MAX_ROWS)
        return -1;
    *row = (int)r - 1;
    *col = (int)c - 1;
    return 1;
}

/* True if the whole string is a plain decimal number. */
static int is_number(const char *s, double *value)
{
    const char *q;
    char *end;

    for (q = s; *q; q++) {
        if (!strchr("0123456789+-.eE", *q))
            return 0;
    }
    *value = strtod(s, &end);
    return end != s && *end == '\0';
}

/* ---- grid access ----------------------------------------------------- */

/*
 * Set a cell from raw input. Empty or NULL text clears the cell.
 * Returns 0 on success.
 * Returns 1 if the cell is outside the grid.
 * Returns 2 if memory ran out. The cell keeps its old contents.
 */
static int sheet_set(int row, int col, const char *text)
{
    Cell *cell;
    char *copy = NULL;
    double value = 0.0;
    cell_type type = CELL_EMPTY;

    if (row < 0 || row >= MAX_ROWS || col < 0 || col >= MAX_COLS)
        return 1;
    if (text && *text) {
        copy = dup_str(text);
        if (!copy)
            return 2;
        if (*text == '=')
            type = CELL_FORMULA;
        else if (is_number(text, &value))
            type = CELL_NUMBER;
        else
            type = CELL_TEXT;
    }
    cell = &grid[row][col];
    free(cell->src);
    cell->src = copy;
    cell->type = type;
    cell->value = value;
    cell->err = ERR_NONE;
    cell->state = 0;
    if (type != CELL_EMPTY) {
        if (row >= used_rows)
            used_rows = row + 1;
        if (col >= used_cols)
            used_cols = col + 1;
    }
    if (!recalc_suspended)
        recalc_all();
    return 0;
}

/* Read-only view of a cell, or NULL if it is outside the grid. */
static const Cell *sheet_get(int row, int col)
{
    if (row < 0 || row >= MAX_ROWS || col < 0 || col >= MAX_COLS)
        return NULL;
    return &grid[row][col];
}

/* Empty the whole grid and free its memory. */
static void sheet_clear(void)
{
    int r, c;
    Cell *cell;

    for (r = 0; r < used_rows; r++) {
        for (c = 0; c < used_cols; c++) {
            cell = &grid[r][c];
            free(cell->src);
            cell->src = NULL;
            cell->type = CELL_EMPTY;
            cell->value = 0.0;
            cell->err = ERR_NONE;
            cell->state = 0;
        }
    }
    used_rows = 0;
    used_cols = 0;
}

/* ---- formula evaluator ----------------------------------------------- */
/*
 * expr   := term   (('+' | '-') term)*
 * term   := factor (('*' | '/') factor)*
 * factor := NUMBER | REF | FUNC '(' REF [':' REF] ')' | '(' expr ')'
 *         | ('-' | '+') factor
 */

static void set_err(Parser *ps, int err)
{
    if (!ps->err)
        ps->err = err;
}

static void skip_ws(Parser *ps)
{
    while (*ps->p == ' ' || *ps->p == '\t')
        ps->p++;
}

/* Make sure a formula cell is evaluated. Returns its ERR_* code. */
static int eval_formula(int row, int col)
{
    Cell *cell = &grid[row][col];
    Parser ps;
    double value;

    if (cell->state == 2)
        return cell->err;
    if (cell->state == 1)
        return ERR_CYCLE;
    if (depth >= MAX_DEPTH)
        return ERR_DEPTH;

    cell->state = 1;
    depth++;
    ps.p = cell->src + 1;   /* skip the '=' */
    ps.err = ERR_NONE;
    value = parse_expr(&ps);
    skip_ws(&ps);
    if (*ps.p != '\0')
        set_err(&ps, ERR_PARSE);
    depth--;

    cell->err = ps.err;
    cell->value = ps.err ? 0.0 : value;
    cell->state = 2;
    return cell->err;
}

/* Value of a cell used directly in arithmetic. */
static double ref_value(Parser *ps, int row, int col)
{
    const Cell *cell = &grid[row][col];
    int err;

    switch (cell->type) {
    case CELL_NUMBER:
        return cell->value;
    case CELL_TEXT:
        set_err(ps, ERR_VALUE);
        return 0.0;
    case CELL_FORMULA:
        err = eval_formula(row, col);
        if (err) {
            set_err(ps, err);
            return 0.0;
        }
        return cell->value;
    default:
        return 0.0;     /* an empty cell counts as 0 */
    }
}

/* Read a reference inside a formula. Returns 0 and sets an error if bad. */
static int parse_cell(Parser *ps, int *row, int *col)
{
    int kind;

    skip_ws(ps);
    kind = parse_ref(&ps->p, row, col);
    if (kind == 0)
        set_err(ps, ERR_PARSE);
    else if (kind < 0)
        set_err(ps, ERR_REF);
    return kind == 1;
}

/* Evaluate SUM, AVG, MIN or MAX. ps->p is at the '(' after the name. */
static double range_func(Parser *ps, const char *name)
{
    enum { FN_SUM, FN_AVG, FN_MIN, FN_MAX };
    int fn, r1, c1, r2, c2, r, c, tmp, err;
    int count = 0;
    double acc = 0.0;
    const Cell *cell;

    if (ci_equal(name, "SUM"))
        fn = FN_SUM;
    else if (ci_equal(name, "AVG") || ci_equal(name, "AVERAGE"))
        fn = FN_AVG;
    else if (ci_equal(name, "MIN"))
        fn = FN_MIN;
    else if (ci_equal(name, "MAX"))
        fn = FN_MAX;
    else {
        set_err(ps, ERR_PARSE);
        return 0.0;
    }

    ps->p++;    /* skip the '(' */
    if (!parse_cell(ps, &r1, &c1))
        return 0.0;
    r2 = r1;
    c2 = c1;
    skip_ws(ps);
    if (*ps->p == ':') {
        ps->p++;
        if (!parse_cell(ps, &r2, &c2))
            return 0.0;
        skip_ws(ps);
    }
    if (*ps->p != ')') {
        set_err(ps, ERR_PARSE);
        return 0.0;
    }
    ps->p++;

    if (r1 > r2) { tmp = r1; r1 = r2; r2 = tmp; }
    if (c1 > c2) { tmp = c1; c1 = c2; c2 = tmp; }
    /* cells beyond the used area are empty, so the loop skips them */
    if (r2 >= used_rows) r2 = used_rows - 1;
    if (c2 >= used_cols) c2 = used_cols - 1;

    for (r = r1; r <= r2; r++) {
        for (c = c1; c <= c2; c++) {
            cell = &grid[r][c];
            if (cell->type == CELL_FORMULA) {
                err = eval_formula(r, c);
                if (err) {
                    set_err(ps, err);
                    return 0.0;
                }
            } else if (cell->type != CELL_NUMBER) {
                continue;   /* text and empty cells are skipped */
            }
            if (count == 0)
                acc = cell->value;
            else if (fn == FN_SUM || fn == FN_AVG)
                acc += cell->value;
            else if (fn == FN_MIN && cell->value < acc)
                acc = cell->value;
            else if (fn == FN_MAX && cell->value > acc)
                acc = cell->value;
            count++;
        }
    }

    if (fn == FN_AVG) {
        if (count == 0) {
            set_err(ps, ERR_DIV0);
            return 0.0;
        }
        return acc / count;
    }
    return acc;
}

static double parse_factor(Parser *ps)
{
    char name[16];
    char *end;
    const char *q;
    double value = 0.0;
    int row, col, kind, n;

    skip_ws(ps);
    if (ps->err)
        return 0.0;

    if (*ps->p == '-' || *ps->p == '+' || *ps->p == '(') {
        char op = *ps->p++;
        if (depth >= MAX_DEPTH) {
            set_err(ps, ERR_DEPTH);
            return 0.0;
        }
        depth++;
        if (op == '(') {
            value = parse_expr(ps);
            skip_ws(ps);
            if (*ps->p == ')')
                ps->p++;
            else
                set_err(ps, ERR_PARSE);
        } else {
            value = parse_factor(ps);
            if (op == '-')
                value = -value;
        }
        depth--;
        return value;
    }

    if (isdigit((unsigned char)*ps->p) || *ps->p == '.') {
        value = strtod(ps->p, &end);
        if (end == ps->p)
            set_err(ps, ERR_PARSE);
        ps->p = end;
        return value;
    }

    if (isalpha((unsigned char)*ps->p)) {
        kind = parse_ref(&ps->p, &row, &col);
        if (kind == 1)
            return ref_value(ps, row, col);
        if (kind < 0) {
            set_err(ps, ERR_REF);
            return 0.0;
        }
        /* not a reference, so it must be a function name */
        n = 0;
        q = ps->p;
        while (isalpha((unsigned char)*q)) {
            if (n < (int)sizeof(name) - 1)
                name[n++] = *q;
            q++;
        }
        name[n] = '\0';
        while (*q == ' ' || *q == '\t')
            q++;
        if (*q == '(') {
            ps->p = q;
            return range_func(ps, name);
        }
    }

    set_err(ps, ERR_PARSE);
    return 0.0;
}

static double parse_term(Parser *ps)
{
    double value = parse_factor(ps);
    double rhs;
    char op;

    for (;;) {
        skip_ws(ps);
        op = *ps->p;
        if (op != '*' && op != '/')
            return value;
        ps->p++;
        rhs = parse_factor(ps);
        if (op == '*') {
            value *= rhs;
        } else if (rhs == 0.0) {
            set_err(ps, ERR_DIV0);
        } else {
            value /= rhs;
        }
    }
}

static double parse_expr(Parser *ps)
{
    double value = parse_term(ps);
    double rhs;
    char op;

    for (;;) {
        skip_ws(ps);
        op = *ps->p;
        if (op != '+' && op != '-')
            return value;
        ps->p++;
        rhs = parse_term(ps);
        if (op == '+')
            value += rhs;
        else
            value -= rhs;
    }
}

/*
 * Evaluate every formula again.
 *
 * A chain of references longer than MAX_DEPTH cells fails with ERR_DEPTH
 * on the first pass. The cells at the far end of the chain still get their
 * values. The loop then evaluates the failed cells again, and each pass
 * reaches MAX_DEPTH cells further. The loop stops when a pass fixes nothing.
 */
static void recalc_all(void)
{
    int r, c;
    long too_deep;
    long last_too_deep = -1;

    for (r = 0; r < used_rows; r++) {
        for (c = 0; c < used_cols; c++) {
            if (grid[r][c].type == CELL_FORMULA)
                grid[r][c].state = 0;
        }
    }
    for (;;) {
        depth = 0;
        too_deep = 0;
        for (r = 0; r < used_rows; r++) {
            for (c = 0; c < used_cols; c++) {
                if (grid[r][c].type != CELL_FORMULA)
                    continue;
                if (eval_formula(r, c) == ERR_DEPTH)
                    too_deep++;
            }
        }
        if (too_deep == 0 || too_deep == last_too_deep)
            return;
        last_too_deep = too_deep;
        for (r = 0; r < used_rows; r++) {
            for (c = 0; c < used_cols; c++) {
                if (grid[r][c].type == CELL_FORMULA
                        && grid[r][c].err == ERR_DEPTH)
                    grid[r][c].state = 0;
            }
        }
    }
}

/* ---- display text ---------------------------------------------------- */

/*
 * Write what a cell shows into buf, using at most `width` characters.
 * buf must hold width + 1 chars, and width must be under 64.
 * A number is rounded to fewer digits until it fits. If it still does not
 * fit, buf is filled with '#'.
 */
static void sheet_format(int row, int col, char *buf, int width)
{
    const Cell *cell = sheet_get(row, col);
    char tmp[64];
    int prec;

    buf[0] = '\0';
    if (!cell || cell->type == CELL_EMPTY)
        return;
    if (cell->type == CELL_TEXT) {
        strncat(buf, cell->src, (size_t)width);
        return;
    }
    if (cell->err) {
        strncat(buf, err_name(cell->err), (size_t)width);
        return;
    }
    /* C89 has no snprintf, so format into a big buffer and check the length */
    for (prec = 10; prec >= 1; prec--) {
        sprintf(tmp, "%.*g", prec, cell->value);
        if ((int)strlen(tmp) <= width) {
            strcpy(buf, tmp);
            return;
        }
    }
    memset(buf, '#', (size_t)width);
    buf[width] = '\0';
}

/* ---- CSV ------------------------------------------------------------- */

static void write_field(FILE *f, const char *s)
{
    const char *q;

    if (!strpbrk(s, ",\"\r\n") && s[0] != ' ' && s[0] != '\t') {
        fputs(s, f);
        return;
    }
    fputc('"', f);
    for (q = s; *q; q++) {
        if (*q == '"')
            fputc('"', f);
        fputc(*q, f);
    }
    fputc('"', f);
}

/* Save the raw input of every cell. Returns 0 on success, 1 on failure. */
static int sheet_save(const char *path)
{
    FILE *f;
    int r, c;
    int last_row = -1;
    int last_col = -1;
    int failed;

    for (r = 0; r < used_rows; r++) {
        for (c = 0; c < used_cols; c++) {
            if (grid[r][c].type != CELL_EMPTY) {
                last_row = r;
                if (c > last_col)
                    last_col = c;
            }
        }
    }

    f = fopen(path, "w");
    if (!f)
        return 1;
    for (r = 0; r <= last_row; r++) {
        for (c = 0; c <= last_col; c++) {
            if (c > 0)
                fputc(',', f);
            if (grid[r][c].src)
                write_field(f, grid[r][c].src);
        }
        fputc('\n', f);
    }
    failed = ferror(f);
    if (fclose(f) != 0)
        failed = 1;
    return failed ? 1 : 0;
}

/*
 * Replace the sheet with the contents of a CSV file.
 * Returns 0 on success.
 * Returns 1 if the file could not be opened. The sheet is unchanged.
 * Returns 2 if the file loaded but some data was dropped. That happens when
 * the file has too many rows or columns, or a field longer than MAX_SRC.
 * Returns 3 if memory ran out part way through.
 */
static int sheet_load(const char *path)
{
    FILE *f;
    char field[MAX_SRC];
    int len = 0;
    int row = 0;
    int col = 0;
    int in_quotes = 0;
    int result = 0;
    int ch, next, end_of_field;

    f = fopen(path, "r");
    if (!f)
        return 1;
    sheet_clear();
    recalc_suspended = 1;

    /* skip a UTF-8 byte order mark, which Excel writes */
    ch = fgetc(f);
    if (ch == 0xEF) {
        fgetc(f);
        fgetc(f);
    } else if (ch != EOF) {
        ungetc(ch, f);
    }

    for (;;) {
        ch = fgetc(f);
        end_of_field = 0;
        if (in_quotes) {
            if (ch == EOF) {
                end_of_field = 1;
            } else if (ch == '"') {
                next = fgetc(f);
                if (next != '"') {
                    in_quotes = 0;
                    if (next != EOF)
                        ungetc(next, f);
                    continue;
                }
            }
        } else if (ch == '"' && len == 0) {
            in_quotes = 1;
            continue;
        } else if (ch == '\r') {
            continue;
        } else if (ch == ',' || ch == '\n' || ch == EOF) {
            end_of_field = 1;
        }

        if (!end_of_field) {
            if (len < MAX_SRC - 1)
                field[len++] = (char)ch;
            else
                result = 2;
            continue;
        }

        field[len] = '\0';
        if (len > 0) {
            switch (sheet_set(row, col, field)) {
            case 1: result = 2; break;
            case 2: result = 3; break;
            default: break;
            }
        }
        len = 0;
        if (ch == ',') {
            col++;
        } else {
            row++;
            col = 0;
        }
        if (ch == EOF || result == 3)
            break;
    }

    fclose(f);
    recalc_suspended = 0;
    recalc_all();
    return result;
}

/* ====================================================================== */
/* FRONT END: command prompt                                              */
/* ====================================================================== */

#define VIEW_ROWS 20
#define VIEW_COLS 8
#define CELL_W    10
#define LINE_LEN  (MAX_SRC + 64)

static int view_row;    /* top-left cell of the visible window */
static int view_col;

static void print_grid(void)
{
    char text[CELL_W + 1];
    char name[3];
    const Cell *cell;
    int r, c, pad;

    printf("\n     ");
    for (c = view_col; c < view_col + VIEW_COLS && c < MAX_COLS; c++) {
        col_name(c, name);
        pad = (CELL_W - (int)strlen(name)) / 2;
        printf("|%*s%-*s", pad, "", CELL_W - pad, name);
    }
    printf("|\n");

    for (r = view_row; r < view_row + VIEW_ROWS && r < MAX_ROWS; r++) {
        printf("%4d ", r + 1);
        for (c = view_col; c < view_col + VIEW_COLS && c < MAX_COLS; c++) {
            cell = sheet_get(r, c);
            sheet_format(r, c, text, CELL_W);
            if (cell->type == CELL_TEXT)
                printf("|%-*s", CELL_W, text);
            else
                printf("|%*s", CELL_W, text);
        }
        printf("|\n");
    }
}

static void print_help(void)
{
    printf("Commands:\n");
    printf("  A1 <input>    set a cell: a number, text, or =formula\n");
    printf("  A1            clear a cell\n");
    printf("  show A1       show the input and value of a cell\n");
    printf("  goto B10      move the view so B10 is at the top left\n");
    printf("  print         print the grid again\n");
    printf("  save <file>   save the sheet as CSV\n");
    printf("  load <file>   load a sheet from CSV\n");
    printf("  help, quit\n");
    printf("Formulas: + - * / ( ) and SUM, AVG, MIN, MAX over a range,\n");
    printf("  for example =A1*2 or =SUM(A1:A10)\n");
}

/* Cut leading and trailing white space. Returns the new start of s. */
static char *trim(char *s)
{
    char *end;

    while (isspace((unsigned char)*s))
        s++;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        end--;
    *end = '\0';
    return s;
}

/* Read a command argument that must be exactly one cell reference. */
static int ref_arg(const char *arg, int *row, int *col)
{
    const char *p = arg;
    int kind = parse_ref(&p, row, col);

    if (kind == 0 || *p != '\0') {
        printf("Expected a cell such as A1.\n");
        return 0;
    }
    if (kind < 0) {
        printf("That cell is outside the grid (A1 to SR%d).\n", MAX_ROWS);
        return 0;
    }
    return 1;
}

static void show_cell(int row, int col)
{
    const Cell *cell = sheet_get(row, col);
    char text[40];
    char name[3];

    col_name(col, name);
    if (cell->type == CELL_EMPTY) {
        printf("%s%d is empty\n", name, row + 1);
        return;
    }
    sheet_format(row, col, text, (int)sizeof(text) - 1);
    printf("%s%d input: %s\n", name, row + 1, cell->src);
    if (cell->type == CELL_FORMULA)
        printf("%s%d value: %s\n", name, row + 1, text);
}

int main(void)
{
    char line[LINE_LEN];
    char *cmd, *arg;
    const char *p;
    int row, col, kind, ch;
    size_t len;

    printf("cells - type help for commands\n");
    print_grid();

    for (;;) {
        printf("> ");
        fflush(stdout);
        if (!fgets(line, (int)sizeof(line), stdin))
            break;
        len = strlen(line);
        if (len == sizeof(line) - 1 && line[len - 1] != '\n') {
            do {
                ch = getchar();
            } while (ch != '\n' && ch != EOF);
            printf("That line is too long.\n");
            continue;
        }

        /* split into the first word and the rest */
        cmd = trim(line);
        if (*cmd == '\0')
            continue;
        arg = cmd;
        while (*arg && !isspace((unsigned char)*arg))
            arg++;
        if (*arg) {
            *arg++ = '\0';
            while (isspace((unsigned char)*arg))
                arg++;
        }

        /* "A1 <input>" sets a cell */
        p = cmd;
        kind = parse_ref(&p, &row, &col);
        if (kind != 0 && *p == '\0') {
            if (kind < 0)
                printf("That cell is outside the grid (A1 to SR%d).\n",
                       MAX_ROWS);
            else if (sheet_set(row, col, arg) != 0)
                printf("Out of memory.\n");
            else
                print_grid();
            continue;
        }

        if (ci_equal(cmd, "quit") || ci_equal(cmd, "exit")) {
            break;
        } else if (ci_equal(cmd, "help")) {
            print_help();
        } else if (ci_equal(cmd, "print")) {
            print_grid();
        } else if (ci_equal(cmd, "show")) {
            if (ref_arg(arg, &row, &col))
                show_cell(row, col);
        } else if (ci_equal(cmd, "goto")) {
            if (ref_arg(arg, &row, &col)) {
                view_row = row;
                view_col = col;
                print_grid();
            }
        } else if (ci_equal(cmd, "save")) {
            if (*arg == '\0')
                printf("Usage: save <file>\n");
            else if (sheet_save(arg) != 0)
                printf("Could not write %s\n", arg);
            else
                printf("Saved %s\n", arg);
        } else if (ci_equal(cmd, "load")) {
            if (*arg == '\0') {
                printf("Usage: load <file>\n");
                continue;
            }
            switch (sheet_load(arg)) {
            case 0:
                view_row = 0;
                view_col = 0;
                print_grid();
                break;
            case 1:
                printf("Could not open %s\n", arg);
                break;
            case 2:
                view_row = 0;
                view_col = 0;
                print_grid();
                printf("Loaded %s, but some data did not fit ", arg);
                printf("and was dropped.\n");
                break;
            default:
                print_grid();
                printf("Out of memory while loading %s\n", arg);
                break;
            }
        } else {
            printf("Unknown command. Type help for the list.\n");
        }
    }

    sheet_clear();
    return 0;
}
