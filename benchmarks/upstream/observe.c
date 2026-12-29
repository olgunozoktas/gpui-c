// Run only on a private, otherwise empty X server. Listen before starting
// the client, timestamp MapNotify immediately, then check title and geometry.
#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>
#include <poll.h>

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    Display *d = XOpenDisplay(NULL);
    int fds[2];
    if (!d || pipe(fds)) return 1;
    XSelectInput(d, DefaultRootWindow(d), SubstructureNotifyMask);
    XSync(d, False);
    pid_t pid = fork();
    if (pid < 0) return 1;
    if (!pid) {
        close(ConnectionNumber(d));
        close(fds[0]);
        if (dup2(fds[1], STDOUT_FILENO) < 0) _exit(1);
        close(fds[1]);
        execl(argv[1], argv[1], (char *)NULL);
        _exit(127);
    }
    close(fds[1]);
    int result = 1;
    struct pollfd ready = {fds[0], POLLIN, 0};
    uint64_t start = 0;
    FILE *pipe_in = fdopen(fds[0], "r");
    if (!pipe_in || poll(&ready, 1, 20000) <= 0 ||
        fscanf(pipe_in, "START %" SCNu64, &start) != 1) goto done;
    for (int i = 0; i < 100; ++i) {
        ready = (struct pollfd){ConnectionNumber(d), POLLIN, 0};
        if (!XPending(d) && poll(&ready, 1, 10000) <= 0) break;
        XEvent event;
        XNextEvent(d, &event);
        if (event.type != MapNotify) continue;
        struct timespec end;
        if (timespec_get(&end, TIME_UTC) != TIME_UTC) break;
        uint64_t stop = (uint64_t)end.tv_sec * 1000000000ULL + (uint64_t)end.tv_nsec;
        Window w = event.xmap.window;
        XWindowAttributes attrs;
        if (!XGetWindowAttributes(d, w, &attrs) || attrs.map_state != IsViewable ||
            attrs.width != 640 || attrs.height != 480) continue;
        char *title = NULL;
        if (!XFetchName(d, w, &title) || !title) continue;
        {
            int match = !strcmp(title, "GPUI Window Probe");
            XFree(title);
            if (!match) continue;
        }
        if (stop <= start) break;
        /* A map event alone need not mean that the first frame was painted. */
        for (int probe = 0; probe < 20000; ++probe) {
            XImage *image = XGetImage(d, w, 320, 240, 1, 1, AllPlanes, ZPixmap);
            if (!image) goto done;
            unsigned long pixel = XGetPixel(image, 0, 0);
            XDestroyImage(image);
            if ((pixel & 0xffffffUL) == 0x00ffffUL) {
                if (timespec_get(&end, TIME_UTC) != TIME_UTC) goto done;
                uint64_t painted = (uint64_t)end.tv_sec * 1000000000ULL + (uint64_t)end.tv_nsec;
                if (painted < stop) goto done;
                printf("%" PRIu64 " %" PRIu64 "\n", stop - start, painted - start);
                result = 0;
                break;
            }
            nanosleep(&(struct timespec){.tv_nsec = 100000}, NULL);
        }
        break;
    }
done:
    if (pipe_in) fclose(pipe_in);
    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
    XCloseDisplay(d);
    return result;
}
