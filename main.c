/*
 * cells - a small spreadsheet in strict C89.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_ROWS  1024
#define MAX_COLS  512   /* columns A..SR */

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
    ERR_PARSE
};

typedef struct {
    double value;   /* number, or result of a formula */
    char *src;      /* what the user typed; NULL when empty */
    cell_type type;
    int err;        /* ERR_* code for a formula result */
    int state;      /* formula evaluation: 0 = not done, 1 = running, 2 = done */
} Cell;

typedef struct {
    const char *p;  /* current position in the formula text */
    int err;        /* first error found, or ERR_NONE */
} Parser;

static Cell grid[MAX_ROWS][MAX_COLS];
static int used_rows;           /* rows 0..used_rows-1 may hold data */
static int used_cols;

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
    default:        return "";
    }
}

/* Write the letters of a column (0 = A) into buf, which holds 3 chars. */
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
 * Returns 0 if the text is not a reference (nothing is consumed),
 * 1 if it is a valid one (row and col are set, zero-based),
 * -1 if it is a reference to a cell outside the grid.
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
 * Returns 0 on success, 1 if the cell is outside the grid,
 * 2 if memory ran out (the cell is left unchanged).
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

    cell->state = 1;
    ps.p = cell->src + 1;   /* skip the '=' */
    ps.err = ERR_NONE;
    value = parse_expr(&ps);
    skip_ws(&ps);
    if (*ps.p != '\0')
        set_err(&ps, ERR_PARSE);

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
        return 0.0;     /* empty counts as 0 */
    }
}

static double parse_factor(Parser *ps)
{
    char *end;
    double value = 0.0;
    int row, col, kind;

    skip_ws(ps);
    if (ps->err)
        return 0.0;

    if (*ps->p == '-' || *ps->p == '+' || *ps->p == '(') {
        char op = *ps->p++;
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

/* Evaluate every formula again. */
static void recalc_all(void)
{
    int r, c;

    for (r = 0; r < used_rows; r++) {
        for (c = 0; c < used_cols; c++) {
            if (grid[r][c].type == CELL_FORMULA)
                grid[r][c].state = 0;
        }
    }
    for (r = 0; r < used_rows; r++) {
        for (c = 0; c < used_cols; c++) {
            if (grid[r][c].type == CELL_FORMULA)
                eval_formula(r, c);
        }
    }
}

int main(void)
{
    printf("cells\n");
    return 0;
}
