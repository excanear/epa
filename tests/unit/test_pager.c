#include "epa/pager.h"
#include "test.h"

#define MORE "-- more: Space = page, Enter = line, q = quit --"
#define CLEAR "\r\033[K"

static char output[2048];

/* Pages text on a 5x20 screen: 4 rows of text plus the prompt. */
static void page(const char *text, const char *keys) {
    FILE *in = fmemopen((void *)keys, strlen(keys) + 1, "r");
    FILE *out = fmemopen(output, sizeof(output), "w");
    epa_page(in, out, text, 5, 20);
    fclose(in);
    fclose(out);
}

int main(void) {
    page("1\n2\n3\n4\n", "");
    CHECK_STR(output, "1\n2\n3\n4\n"); /* fits: no prompt */
    page("1\n2\n3\n4\n5\n", " ");
    CHECK_STR(output, "1\n2\n3\n4\n" MORE CLEAR "5\n");
    page("1\n2\n3\n4\n5\n6\n7\n", "\r q");
    CHECK_STR(output, "1\n2\n3\n4\n" MORE CLEAR "5\n" MORE CLEAR "6\n7\n");
    page("1\n2\n3\n4\n5\n", "q");
    CHECK_STR(output, "1\n2\n3\n4\n" MORE CLEAR);

    /* 21 columns take two rows; 20 two-byte characters take one */
    page("123456789012345678901\n2\n3\n4\n", " ");
    CHECK_STR(output, "123456789012345678901\n2\n3\n" MORE CLEAR "4\n");
    page("\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251"
         "\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251\n2\n3\n4\n", "");
    CHECK(strstr(output, MORE) == NULL);

    /* a line taller than the screen must not loop forever */
    char tall[200];
    memset(tall, 'x', sizeof(tall));
    strcpy(tall + 150, "\nend\n");
    page(tall, " ");
    CHECK(strstr(output, MORE CLEAR "end\n") != NULL);
    return TEST_RESULT();
}
