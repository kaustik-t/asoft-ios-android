// Guest startup service for the HIDL controller on the OnePlus 12.
typedef void *object;
typedef __SIZE_TYPE__ usize;
extern unsigned bootstrap_port;
extern int sysctlbyname(const char *, void *, usize *, void *, usize);
extern char *strstr(const char *, const char *);
extern object xpc_pipe_create_from_port(unsigned, unsigned long long);
extern object xpc_dictionary_create(const char **, const object *, usize);
extern void xpc_dictionary_set_uint64(object, const char *, unsigned long long);
extern int pause(void);
extern unsigned sleep(unsigned);
extern void xpc_dictionary_set_int64(object, const char *, long long);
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

// launchctl kill SIGTERM for one named guest job. Its Mach services are
// activated on demand, so the next scan starts it with the configured transport.
static int reload_bluetooth(object pipe, unsigned type, unsigned uid, int console)
{
    object request = xpc_dictionary_create(0, 0, 0);
    object reply = 0;
    if (!request) return -1;
    xpc_dictionary_set_uint64(request, "type", type);
    xpc_dictionary_set_uint64(request, "handle", uid);
    xpc_dictionary_set_uint64(request, "subsystem", 3);
    xpc_dictionary_set_uint64(request, "routine", 812);
    xpc_dictionary_set_string(request, "name", "com.apple.bluetoothd");
    xpc_dictionary_set_int64(request, "signal", 15);
    int error = _xpc_pipe_interface_routine(pipe, 0, request, &reply, 0);
    if (!error) error = reply ? (int)xpc_dictionary_get_int64(reply, "error") : -1;
    dprintf(console, "oneplus-bt: domain %u/%u service reload result %d\n", type, uid, error);
    return error;
}

// A successful service stays idle until shutdown. Only failed starts need
// another spawn, so they can inherit the manager's newly available port.
static void stay_configured(void)
{
    for (;;) pause();
}

int main(void)
{
    char args[2048] = {0};
    usize size = sizeof(args) - 1;
    if (sysctlbyname("kern.bootargs", args, &size, 0, 0)) return 1;
    if (!strstr(args, " asoft_bt_h4=1")) stay_configured();
    if (!bootstrap_port || bootstrap_port == ~0u) return 1;
    object pipe = xpc_pipe_create_from_port(bootstrap_port, 0);
    if (!pipe) return 1;
    int console = open("/dev/console", 1);
    if (configure_domain(pipe, 1, 0, console)) return 1;
    // The system domain owns bluetoothd. The mobile domain can appear later.
    int user_ready = 0;
    for (unsigned attempt = 0; attempt < 6; ++attempt) {
        if (!configure_domain(pipe, 2, 501, console)) {
            user_ready = 1;
            break;
        }
        sleep(5);
    }
    // launchd returns 113 when the job is absent from this domain.
    if (reload_bluetooth(pipe, 1, 0, console) == 113 && user_ready)
        reload_bluetooth(pipe, 2, 501, console);
    stay_configured();
    return 0;
}
