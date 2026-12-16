// Guest startup service for the HIDL controller on the OnePlus 12.
typedef void *object;
typedef __SIZE_TYPE__ usize;
extern unsigned bootstrap_port;
extern int sysctlbyname(const char *, void *, usize *, void *, usize);
extern char *strstr(const char *, const char *);
extern object xpc_pipe_create_from_port(unsigned, unsigned long long);
extern object xpc_dictionary_create(const char **, const object *, usize);
extern void xpc_dictionary_set_uint64(object, const char *, unsigned long long);
extern unsigned sleep(unsigned);
extern void xpc_dictionary_set_string(object, const char *, const char *);
extern void xpc_dictionary_set_value(object, const char *, object);
extern long long xpc_dictionary_get_int64(object, const char *);
extern int _xpc_pipe_interface_routine(object, unsigned long long, object, object *, unsigned long long);
extern int open(const char *, int, ...);
extern int dprintf(int, const char *, ...);

static int configure_domain(object pipe, unsigned type, unsigned uid, int console)
{
    object request = xpc_dictionary_create(0, 0, 0);
    object env = xpc_dictionary_create(0, 0, 0);
    object reply = 0;
    if (!request || !env) return -1;
    // Set the environment in the same launchd domain that owns the job.
    xpc_dictionary_set_uint64(request, "type", type);
    xpc_dictionary_set_uint64(request, "handle", uid);
    xpc_dictionary_set_uint64(request, "subsystem", 3);
    xpc_dictionary_set_uint64(request, "routine", 819);
    xpc_dictionary_set_string(env, "BT_HCI_TRANSPORT", "H4:POSIX");
    xpc_dictionary_set_value(request, "envvars", env);
    int error = _xpc_pipe_interface_routine(pipe, 0, request, &reply, 0);
    if (!error) error = reply ? (int)xpc_dictionary_get_int64(reply, "error") : -1;
    dprintf(console, "oneplus-bt: domain %u/%u H4 setup result %d\n", type, uid, error);
    return error;
}

// The guest gives only the original service manager its bootstrap port, after
// it starts. Keep its PID across exec so later services inherit the same port.
extern unsigned mach_task_self_;
extern int task_get_special_port(unsigned, int, unsigned *);
extern int mach_port_deallocate(unsigned, unsigned);
extern int strcmp(const char *, const char *);
extern int fork(void), usleep(unsigned), execv(const char *, char *const []);
extern void _exit(int);

int main(int argc, char **argv)
{
    int console = open("/dev/console", 1);
    if (argc == 2 && !strcmp(argv[1], "--configure")) {
        object pipe = xpc_pipe_create_from_port(bootstrap_port, 0);
        if (!pipe) return 1;
        configure_domain(pipe, 1, 0, console);
        for (unsigned i = 0; i < 6; ++i) {
            if (!configure_domain(pipe, 2, 501, console)) return 0;
            sleep(1);
        }
        return 1;
    }

    char args[2048] = {0};
    usize size = sizeof(args) - 1;
    if (!sysctlbyname("kern.bootargs", args, &size, 0, 0) && strstr(args, " asoft_bt_h4=1")) {
        for (unsigned i = 0; i < 120; ++i) {
            unsigned port = 0;
            if (!task_get_special_port(mach_task_self_, 4, &port) && port && port != ~0u) {
                mach_port_deallocate(mach_task_self_, port);
                if (fork() == 0) {
                    char *child[] = {argv[0], "--configure", 0};
                    execv("/private/var/oneios/bin/oneios-init", child);
                    _exit(1);
                }
                break;
            }
            usleep(250000);
        }
    }
    execv("/private/var/ngpu/bluetooth/stock/oneios-init", argv);
    dprintf(console, "oneplus-bt: stock service manager exec failed\n");
    return 1;
}
