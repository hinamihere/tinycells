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

typedef struct {
    double value;   /* number, or result of a formula */
    char *src;      /* what the user typed; NULL when empty */
    cell_type type;
} Cell;

static Cell grid[MAX_ROWS][MAX_COLS];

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

int main(void)
{
    printf("cells\n");
    return 0;
}
