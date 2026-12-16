/* Run once per guest boot. Earlier kernels mount this Data directory at next boot. */
#ifdef __APPLE__
/* Stable Darwin libc ABI, so the Android build needs no Apple SDK. */
extern int open(const char *, int, ...), openat(int, const char *, int, ...);
extern int mkdirat(int, const char *, unsigned short), close(int), *__error(void);
extern long read(int, void *, unsigned long), write(int, const void *, unsigned long);
extern int unlinkat(int, const char *, int), fsync(int), getpid(void);
extern int renameatx_np(int, const char *, int, const char *, unsigned int);
#define publish(d, n, p) renameatx_np(d, n, d, p, 4) /* RENAME_EXCL */
#define O_CREAT 0x200
#define O_EXCL 0x800
#define O_WRONLY 1
#define errno (*__error())
#define EEXIST 17
#define O_NOFOLLOW 0x100
#define O_DIRECTORY 0x100000
#else
#define _GNU_SOURCE
#include <errno.h>
#include <sys/syscall.h>
#define publish(d, n, p) syscall(SYS_renameat2, d, n, d, p, 1)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static int directory(int parent, const char *name, int create) {
    if (parent < 0) return -1;
    if (create && mkdirat(parent, name, 0755) < 0 && errno != EEXIST) return -1;
    return openat(parent, name, O_DIRECTORY | O_NOFOLLOW);
}

int main(void) {
    const char *plugin = "H9ISP.mediacapture";
    int var = open("/private/var", O_DIRECTORY | O_NOFOLLOW);
    int ngpu = directory(var, "ngpu", 0);
    int camera = directory(ngpu, "camera", 0);
    int source = directory(camera, "MediaCapture", 0);
    if (source < 0) return 1;
    int oneios = directory(var, "oneios", 0);
    int addons = directory(oneios, "addons", 1);
    int dest = directory(addons, "MediaCapture", 1);
    if (dest < 0) return 2;
    int existing = openat(dest, plugin, O_NOFOLLOW);
    if (existing >= 0) return 0;
    int input = openat(source, plugin, O_NOFOLLOW);
    if (input < 0) return 3;
    char temp[] = ".h9isp-00000000";
    unsigned pid = (unsigned)getpid();
    for (unsigned i = 0; i < 8; ++i, pid >>= 4)
        temp[sizeof(temp) - 2 - i] = "0123456789abcdef"[pid & 15];
    int output = openat(dest, temp, O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW, 0755);
    if (output < 0) return 4;
    char buffer[4096];
    long count;
    int status = 5;
    while ((count = read(input, buffer, sizeof(buffer))) > 0) {
        long offset = 0;
        while (offset < count) {
            long n = write(output, buffer + offset, count - offset);
            if (n <= 0) goto finish;
            offset += n;
        }
    }
    if (count == 0 && fsync(output) == 0 &&
        (publish(dest, temp, plugin) == 0 || errno == EEXIST)) status = 0;
finish:
    close(output);
    unlinkat(dest, temp, 0);
    return status;
}
