#include "transfer/tr_transfer.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int check_upload(tr_transfer_t *t, const char *name, const char *path,
                        bool directory, const char *expected) {
    tr_upload_handle_t h;
    char err[256] = {0};
    int status;
    if (tr_transfer_begin_upload(t, name, "downloads", path, NULL, NULL,
                                 directory, &h, &status, err, sizeof(err))) {
        fprintf(stderr, "%s: %d %s\n", expected, status, err);
        return 1;
    }
    if (tr_transfer_finish_upload(t, &h)) {
        fprintf(stderr, "Failed to publish %s\n", expected);
        return 1;
    }
    int failed = access(expected, F_OK) != 0;
    if (failed) fprintf(stderr, "Expected %s, saved %s\n", expected, h.full_path);
    if ((directory ? rmdir(h.full_path) : unlink(h.full_path)) != 0) return 1;
    return failed;
}

int main(void) {
    char tmp[] = "upload-names-XXXXXX";
    char root[PATH_MAX];
    if (!mkdtemp(tmp) || chdir(tmp) || !getcwd(root, sizeof(root)) ||
        setenv("HOME", root, 1) || setenv("XDG_DOWNLOAD_DIR", root, 1)) return 1;
    tr_transfer_t *t = tr_transfer_create();
    if (!t) return 1;

    int failed = check_upload(t, "report%2520Q4.txt", "folder%2Freport%2520Q4.txt",
                              false, "folder/report%20Q4.txt");
    failed |= check_upload(t, "a%252Fb", "folder%2Fa%252Fb", false, "folder/a%2Fb");
    failed |= check_upload(t, "space%20here", "folder%2Fspace%20here", false, "folder/space here");
    failed |= check_upload(t, "file%2520name", NULL, false, "file%20name");
    failed |= check_upload(t, "dir%2520name", NULL, true, "dir%20name");
    failed |= check_upload(t, "empty", "folder%2Fempty%2520dir", true, "folder/empty%20dir");

    tr_transfer_destroy(t);
    if (rmdir("folder") || rmdir(".cache/tailremote/drops") || rmdir(".cache/tailremote") ||
        rmdir(".cache") || chdir("..") || rmdir(tmp)) return 1;
    return failed;
}
