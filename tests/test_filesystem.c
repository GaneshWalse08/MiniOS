#include "test.h"

#include "common/platform.h"
#include "filesystem/filesystem.h"

static FileSystem fs;
static char root[512];

static void delete_all(void)
{
    FileInfo *files = NULL;
    size_t count = 0;
    CHECK(fs_list(&fs, &files, &count) == MINIOS_OK);
    for (size_t i = 0; i < count; i++)
        CHECK(fs_delete(&fs, files[i].name) == MINIOS_OK);
    free(files);
}

/* True if the file holds exactly this text. */
static int holds(const char *name, const char *expected)
{
    char *data = NULL;
    size_t size = 0;
    if (fs_read(&fs, name, &data, &size) != MINIOS_OK)
        return 0;
    int same = size == strlen(expected) && memcmp(data, expected, size) == 0;
    free(data);
    return same;
}

static void test_names(void)
{
    static const char *const good[] = {
        "a", "notes.txt", "A-b_c.1", "a..b", "console.txt", "com.txt", "com10", "nullify",
        "123456789012345678901234567890123456789012345678901234567890123" /* 63 */
    };
    static const char *const bad[] = {
        "", ".", "..", ".hidden", "name.", "a/b", "../a", "..\\a", "/etc/passwd", "C:x",
        "a b", "a*", "caf\xc3\xa9", "a\n", "con", "CON", "Con.txt", "nul.tar.gz", "COM1",
        "lpt9.txt", "aux", "prn.x",
        "1234567890123456789012345678901234567890123456789012345678901234" /* 64 */
    };
    for (size_t i = 0; i < sizeof good / sizeof good[0]; i++)
        CHECK(fs_name_is_valid(good[i]));

    /* No operation may accept a bad name. */
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        char *data = NULL;
        size_t size = 0;
        FileInfo info;
        CHECK(!fs_name_is_valid(bad[i]));
        CHECK(fs_create(&fs, bad[i]) == MINIOS_ERR_INVALID);
        CHECK(fs_write(&fs, bad[i], "x", 1) == MINIOS_ERR_INVALID);
        CHECK(fs_append(&fs, bad[i], "x", 1) == MINIOS_ERR_INVALID);
        CHECK(fs_read(&fs, bad[i], &data, &size) == MINIOS_ERR_INVALID);
        CHECK(fs_delete(&fs, bad[i]) == MINIOS_ERR_INVALID);
        CHECK(fs_info(&fs, bad[i], &info) == MINIOS_ERR_INVALID);
    }
}

static void test_life_of_a_file(void)
{
    FileInfo info;
    CHECK(fs_create(&fs, "notes.txt") == MINIOS_OK);
    CHECK(holds("notes.txt", ""));
    CHECK(fs_write(&fs, "notes.txt", "Hello\n", 6) == MINIOS_OK);
    CHECK(holds("notes.txt", "Hello\n")); /* no newline conversion */
    CHECK(fs_append(&fs, "notes.txt", "World", 5) == MINIOS_OK);
    CHECK(holds("notes.txt", "Hello\nWorld"));

    CHECK(fs_create(&fs, "notes.txt") == MINIOS_ERR_EXISTS);
    CHECK(holds("notes.txt", "Hello\nWorld")); /* untouched */

    CHECK(fs_info(&fs, "notes.txt", &info) == MINIOS_OK);
    CHECK_STR(info.name, "notes.txt");
    CHECK(info.size == 11);
    double age = difftime(time(NULL), info.modified);
    CHECK(age > -5.0 && age < 60.0);

    CHECK(fs_write(&fs, "notes.txt", "Hi", 2) == MINIOS_OK); /* shorter */
    CHECK(holds("notes.txt", "Hi"));

    /* A second instance, as after a restart, finds the same data. */
    FileSystem restarted;
    char *data = NULL;
    size_t size = 0;
    CHECK(fs_init(&restarted, root) == MINIOS_OK);
    CHECK(fs_read(&restarted, "notes.txt", &data, &size) == MINIOS_OK && size == 2);
    free(data);

    CHECK(fs_delete(&fs, "notes.txt") == MINIOS_OK);
    CHECK(fs_info(&fs, "notes.txt", &info) == MINIOS_ERR_UNKNOWN);
}

static void test_missing_file(void)
{
    char *data = NULL;
    size_t size = 0;
    CHECK(fs_read(&fs, "none", &data, &size) == MINIOS_ERR_UNKNOWN);
    CHECK(fs_write(&fs, "none", "x", 1) == MINIOS_ERR_UNKNOWN);
    CHECK(fs_append(&fs, "none", "x", 1) == MINIOS_ERR_UNKNOWN);
    CHECK(fs_delete(&fs, "none") == MINIOS_ERR_UNKNOWN);

    /* The same when the directory itself does not exist. */
    FileSystem nowhere;
    char path[600];
    FileInfo *files = NULL;
    size_t count = 9;
    snprintf(path, sizeof path, "%s_missing", root);
    CHECK(fs_init(&nowhere, path) == MINIOS_OK);
    CHECK(fs_read(&nowhere, "none", &data, &size) == MINIOS_ERR_UNKNOWN);
    CHECK(fs_list(&nowhere, &files, &count) == MINIOS_OK && count == 0 && files == NULL);
    CHECK(fs_init(&nowhere, "") == MINIOS_ERR_RANGE);
}

static void test_size_limit(void)
{
    static char big[FS_MAX_FILE_SIZE + 1];
    char *data = NULL;
    size_t size = 0;
    memset(big, 'x', sizeof big);
    CHECK(fs_create(&fs, "big") == MINIOS_OK);
    CHECK(fs_write(&fs, "big", big, FS_MAX_FILE_SIZE + 1) == MINIOS_ERR_LIMIT);
    CHECK(holds("big", ""));
    CHECK(fs_write(&fs, "big", big, FS_MAX_FILE_SIZE) == MINIOS_OK);
    CHECK(fs_append(&fs, "big", "x", 1) == MINIOS_ERR_LIMIT);
    CHECK(fs_append(&fs, "big", "", 0) == MINIOS_OK);
    CHECK(fs_read(&fs, "big", &data, &size) == MINIOS_OK && size == FS_MAX_FILE_SIZE);
    free(data);
    CHECK(fs_delete(&fs, "big") == MINIOS_OK);
}

static void test_list(void)
{
    char name[16];
    char path[600];
    for (int i = 39; i >= 0; i--) { /* more than the first allocation holds */
        snprintf(name, sizeof name, "f%02d", i);
        CHECK(fs_create(&fs, name) == MINIOS_OK);
    }
    /* Neither a directory nor a file with a foreign name is listed. */
    snprintf(path, sizeof path, "%s/folder", root);
    CHECK(platform_make_directory(path) == MINIOS_OK);
    snprintf(path, sizeof path, "%s/.write.tmp", root);
    FILE *stray = fopen(path, "wb");
    CHECK(stray != NULL);
    if (stray != NULL)
        fclose(stray);

    FileInfo *files = NULL;
    size_t count = 0;
    CHECK(fs_list(&fs, &files, &count) == MINIOS_OK && count == 40);
    for (size_t i = 0; i < count; i++) {
        snprintf(name, sizeof name, "f%02d", (int)i);
        CHECK_STR(files[i].name, name);
    }
    free(files);

    /* A directory is not a file, even if its name is valid. */
    char *data = NULL;
    size_t size = 0;
    CHECK(fs_read(&fs, "folder", &data, &size) == MINIOS_ERR_IO);
    CHECK(fs_delete(&fs, "folder") == MINIOS_ERR_IO);
    CHECK(fs_create(&fs, "folder") == MINIOS_ERR_EXISTS);
    remove(path);
    delete_all();
}

int main(int argc, char **argv)
{
    snprintf(root, sizeof root, "%s/fs_storage", argc > 1 ? argv[1] : ".");
    CHECK(fs_init(&fs, root) == MINIOS_OK);
    delete_all(); /* in case an earlier run was interrupted */
    test_names();
    test_life_of_a_file();
    test_missing_file();
    test_size_limit();
    test_list();
    return test_summary("filesystem");
}
