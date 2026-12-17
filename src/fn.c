/* daw4all · Kim Schultz · @kimschultz.jpg · kimschultz.com.br
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Based on decks4all plat_fn_open. Never grab the device. ArkOS4Clone
 * also needs FN for volume and brightness. Query the current key state
 * before dispatching SDL edges, including on wake from the idle wait. */
#include "daw.h"
#if defined(__linux__) && !defined(__ANDROID__)
#include <fcntl.h>
#include <glob.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <errno.h>

static int fd[4], count;
static int code;
static int has_key(int dev, int capabilities) {
    unsigned char bits[KEY_MAX / 8 + 1] = {0};
    unsigned long req = capabilities ? EVIOCGBIT(EV_KEY, sizeof bits) : EVIOCGKEY(sizeof bits);
    if (ioctl(dev, req, bits) < 0) return -1;
    return (bits[code / 8] >> (code % 8)) & 1;
}
int fn_open(void) {
    code = envi("D4A_FN_CODE", KEY_FN);
    if (code <= 0 || code > KEY_MAX) return 0;
    glob_t paths = {0};
    if (!glob("/dev/input/event*", 0, NULL, &paths)) {
        for (size_t i = 0; i < paths.gl_pathc && count < 4; i++) {
            int dev = open(paths.gl_pathv[i], O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (dev < 0) continue;
            if (has_key(dev, 1) == 1) {
                d4a_log("pad: FN key %d on %s", code, paths.gl_pathv[i]);
                fd[count++] = dev;
            } else close(dev);
        }
    }
    globfree(&paths);
    if (!count) d4a_log("pad: no readable FN key %d, trying SDL Guide / Tab", code);
    return count;
}
void fn_poll(double t) {
    int down = 0;
    for (int i = 0; i < count; i++) {
        int v;
        do { v = has_key(fd[i], 0); } while (v < 0 && errno == EINTR);
        if (v < 0) { close(fd[i]); fd[i--] = fd[--count]; }
        else down |= v;
    }
    fn_source(FN_DEVICE, down, t);
}
void fn_close(void) { while (count) close(fd[--count]); }
#else
int fn_open(void) { return 0; }
void fn_poll(double t) { (void)t; }
void fn_close(void) {}
#endif
