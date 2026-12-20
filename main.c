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

int main(void)
{
    printf("cells\n");
    return 0;
}
