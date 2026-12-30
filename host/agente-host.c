#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>

#define WMCTRL "/usr/bin/wmctrl"
#define XFCONF "/usr/bin/xfconf-query"
#define NOTIFY "/usr/bin/notify-send"

static void usage(void) {
    fprintf(stderr,
        "agente-host\n\n"
        "Comandi:\n"
        "  xfce channels\n"
        "  xfce appearance|desktop|panels|power|windows\n"
        "  windows list|geometry\n"
        "  windows activate ID\n"
        "  windows move ID X Y\n"
        "  windows resize ID WIDTH HEIGHT\n"
        "  notify MESSAGE\n"
    );
    exit(2);
}

static void execute(const char *path, char *const args[]) {
    execv(path, args);
    perror("execv");
    exit(1);
}

static int valid_id(const char *id) {
    size_t len = strlen(id);

    if (len < 3 || len > 18)
        return 0;

    if (id[0] != '0' || id[1] != 'x')
        return 0;

    for (size_t i = 2; i < len; i++) {
        if (!isxdigit((unsigned char)id[i]))
            return 0;
    }

    return 1;
}

static int valid_number(
    const char *text,
    long min,
    long max
) {
    char *end;
    long value;

    if (!text || !*text)
        return 0;

    for (const char *p = text; *p; p++) {
        if (!isdigit((unsigned char)*p))
            return 0;
    }

    errno = 0;
    value = strtol(text, &end, 10);

    return errno == 0 &&
           *end == '\0' &&
           value >= min &&
           value <= max;
}

static void xfce(int argc, char **argv) {
    if (argc != 3)
        usage();

    if (!strcmp(argv[2], "channels")) {
        char *args[] = {
            "xfconf-query", "-l", NULL
        };
        execute(XFCONF, args);
    }

    const char *channel = NULL;

    if (!strcmp(argv[2], "appearance"))
        channel = "xsettings";
    else if (!strcmp(argv[2], "desktop"))
        channel = "xfce4-desktop";
    else if (!strcmp(argv[2], "panels"))
        channel = "xfce4-panel";
    else if (!strcmp(argv[2], "power"))
        channel = "xfce4-power-manager";
    else if (!strcmp(argv[2], "windows"))
        channel = "xfwm4";
    else
        usage();

    char *args[] = {
        "xfconf-query",
        "-c",
        (char *)channel,
        "-lv",
        NULL
    };

    execute(XFCONF, args);
}

static void windows(int argc, char **argv) {
    if (argc < 3)
        usage();

    const char *action = argv[2];

    if (!strcmp(action, "list") && argc == 3) {
        char *args[] = {
            "wmctrl", "-l", NULL
        };
        execute(WMCTRL, args);
    }

    if (!strcmp(action, "geometry") && argc == 3) {
        char *args[] = {
            "wmctrl", "-lG", NULL
        };
        execute(WMCTRL, args);
    }

    if (!strcmp(action, "activate") && argc == 4) {
        if (!valid_id(argv[3]))
            usage();

        char *args[] = {
            "wmctrl", "-ia", argv[3], NULL
        };

        execute(WMCTRL, args);
    }

    if (!strcmp(action, "move") && argc == 6) {
        if (!valid_id(argv[3]) ||
            !valid_number(argv[4], 0, 8192) ||
            !valid_number(argv[5], 0, 8192))
            usage();

        char geometry[128];

        snprintf(
            geometry,
            sizeof(geometry),
            "0,%s,%s,-1,-1",
            argv[4],
            argv[5]
        );

        char *args[] = {
            "wmctrl",
            "-ir",
            argv[3],
            "-e",
            geometry,
            NULL
        };

        execute(WMCTRL, args);
    }

    if (!strcmp(action, "resize") && argc == 6) {
        if (!valid_id(argv[3]) ||
            !valid_number(argv[4], 200, 8192) ||
            !valid_number(argv[5], 150, 8192))
            usage();

        char geometry[128];

        snprintf(
            geometry,
            sizeof(geometry),
            "0,-1,-1,%s,%s",
            argv[4],
            argv[5]
        );

        char *args[] = {
            "wmctrl",
            "-ir",
            argv[3],
            "-e",
            geometry,
            NULL
        };

        execute(WMCTRL, args);
    }

    usage();
}

static void notify_user(int argc, char **argv) {
    if (argc != 3)
        usage();

    if (strlen(argv[2]) > 500)
        usage();

    char *args[] = {
        "notify-send",
        "--app-name=Krab",
        "--urgency=normal",
        "--expire-time=8000",
        "--",
        "Krab",
        argv[2],
        NULL
    };

    execute(NOTIFY, args);
}

int main(int argc, char **argv) {
    if (argc < 2)
        usage();

    if (!strcmp(argv[1], "xfce"))
        xfce(argc, argv);

    if (!strcmp(argv[1], "windows"))
        windows(argc, argv);

    if (!strcmp(argv[1], "notify"))
        notify_user(argc, argv);

    usage();
    return 2;
}
