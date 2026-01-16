/*
 * test_sqlite.c - SQLite compilation and initialization test
 *
 * Tests that SQLite library compiles and can be initialized.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include "sqlite3.h"

int main(void) {
    sqlite3 *db;
    int rc;

    printf("Testing SQLite library...\n");

    /* Open in-memory database */
    rc = sqlite3_open(":memory:", &db);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Cannot open database: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return 1;
    }

    printf("SQLite initialized successfully: %p\n", (void*)db);
    printf("SQLite version: %s\n", sqlite3_libversion());

    /* Close database */
    sqlite3_close(db);

    printf("Test PASSED\n");
    return 0;
}
