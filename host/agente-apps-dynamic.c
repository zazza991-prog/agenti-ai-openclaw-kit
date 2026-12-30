#define _XOPEN_SOURCE 700
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef APPROVED_APPS_PATH
#define APPROVED_APPS_PATH "/etc/agente/approved-apps.conf"
#endif
#define MAX_APPS 64

typedef struct { char *id, *name, *path, *argument; } Application;
static Application apps[MAX_APPS];
static size_t app_count = 0;

static int valid_id(const char *id) {
    size_t n = strlen(id);
    if (n < 1 || n > 40) return 0;
    for (size_t i = 0; i < n; ++i)
        if (!((id[i] >= 'a' && id[i] <= 'z') ||
              (id[i] >= '0' && id[i] <= '9') || id[i] == '-')) return 0;
    return 1;
}
static void load_approved_apps(void) {
    struct stat st;
    if (lstat(APPROVED_APPS_PATH, &st) || !S_ISREG(st.st_mode) ||
        st.st_uid != 0 || (st.st_mode & 022) != 0) {
        fprintf(stderr, "Unsafe or missing approved apps configuration\n");
        exit(1);
    }
    FILE *f = fopen(APPROVED_APPS_PATH, "r");
    if (!f) { perror("approved apps"); exit(1); }
    char *line = NULL;
    size_t capacity = 0;
    while (getline(&line, &capacity, f) != -1) {
        size_t len = strlen(line);
        if (len > 512) { fprintf(stderr, "Configuration line too long\n"); exit(1); }
        if (len && line[len - 1] == '\n') line[--len] = '\0';
        if (!len || line[0] == '#') continue;
        char *fields[4];
        char *cursor = line;
        for (int i = 0; i < 3; ++i) {
            fields[i] = cursor;
            char *sep = strchr(cursor, '|');
            if (!sep) { fprintf(stderr, "Invalid configuration entry\n"); exit(1); }
            *sep = '\0'; cursor = sep + 1;
        }
        fields[3] = cursor;
        if (strchr(cursor, '|') || !valid_id(fields[0]) ||
            !*fields[1] || strlen(fields[1]) > 100 ||
            strncmp(fields[2], "/usr/bin/", 9) != 0 ||
            strchr(fields[2] + 9, '/') ||
            !*fields[3] || strlen(fields[3]) > 80 ||
            (fields[3][0] != '-' && fields[3][0] != '\0' && fields[3][0] != '+')) {
            fprintf(stderr, "Invalid approved app entry\n"); exit(1);
        }
        if (app_count == MAX_APPS) { fprintf(stderr, "Too many apps\n"); exit(1); }
        for (size_t i = 0; i < app_count; ++i)
            if (!strcmp(apps[i].id, fields[0])) { fprintf(stderr, "Duplicate ID\n"); exit(1); }
        Application *a = &apps[app_count++];
        a->id = strdup(fields[0]); a->name = strdup(fields[1]);
        a->path = strdup(fields[2]);
        a->argument = strcmp(fields[3], "-") ? strdup(fields[3]) : NULL;
        if (!a->id || !a->name || !a->path ||
            (strcmp(fields[3], "-") && !a->argument)) exit(1);
    }
    free(line);
    fclose(f);
}

static void usage(void) {
    fprintf(stderr, "Usage: agente-apps list | search NAME | launch ID | open PATH | show DIR\n");
    exit(2);
}
static int contains_ci(const char *text, const char *needle) {
    if (!*needle) return 1;
    for (; *text; ++text) {
        const unsigned char *a = (const unsigned char *)text;
        const unsigned char *b = (const unsigned char *)needle;
        while (*a && *b && tolower(*a) == tolower(*b)) { ++a; ++b; }
        if (!*b) return 1;
    }
    return 0;
}
static void report_child_error(int fd, int error) {
    ssize_t written;
    do {
        written = write(fd, &error, sizeof(error));
    } while (written < 0 && errno == EINTR);
    _exit(127);
}
static int allowed_path(const char *input, char resolved[PATH_MAX], int directory) {
    static const char *roots[] = {
        "/home/UTENTE_LINUX/Documenti",
        "/home/UTENTE_LINUX/Scaricati",
        "/home/UTENTE_LINUX/agente/data/workspace"
    };
    if (!input || input[0] != '/' || !realpath(input, resolved)) return 0;
    struct stat st;
    if (stat(resolved, &st) != 0 ||
        (directory ? !S_ISDIR(st.st_mode) : !S_ISREG(st.st_mode))) return 0;
    for (size_t i = 0; i < sizeof(roots)/sizeof(roots[0]); ++i) {
        char root[PATH_MAX];
        if (!realpath(roots[i], root)) continue;
        size_t len = strlen(root);
        if (strncmp(resolved, root, len) == 0 &&
            (resolved[len] == '/' || resolved[len] == '\0')) return 1;
    }
    return 0;
}

static const Application *find_app(const char *id) {
    for (size_t i = 0; i < app_count; ++i)
        if (strcmp(apps[i].id, id) == 0) return &apps[i];
    return NULL;
}

static int launch(const Application *app, const char *file) {
    struct stat st;
    if (stat(app->path, &st) != 0 || !S_ISREG(st.st_mode) ||
        access(app->path, X_OK) != 0) {
        fprintf(stderr, "Executable unavailable: %s\n", app->path);
        return 1;
    }
    int pipefd[2];
    if (pipe(pipefd) != 0) { perror("pipe"); return 1; }
    if (fcntl(pipefd[1], F_SETFD, FD_CLOEXEC) == -1) {
        perror("fcntl"); close(pipefd[0]); close(pipefd[1]); return 1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork"); close(pipefd[0]); close(pipefd[1]); return 1;
    }
    if (pid == 0) {
        close(pipefd[0]);
        if (setsid() == -1) report_child_error(pipefd[1], errno);
        pid_t grandchild = fork();
        if (grandchild < 0) report_child_error(pipefd[1], errno);
        if (grandchild > 0) _exit(0);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull < 0) report_child_error(pipefd[1], errno);
        if (dup2(devnull, STDIN_FILENO) < 0 ||
            dup2(devnull, STDOUT_FILENO) < 0 ||
            dup2(devnull, STDERR_FILENO) < 0)
            report_child_error(pipefd[1], errno);
        if (devnull > STDERR_FILENO) close(devnull);
        char *const args[] = {
            (char *)app->path, (char *)app->argument, (char *)file, NULL
        };
        char *const no_arg[] = {(char *)app->path, (char *)file, NULL};
        execv(app->path, app->argument ? args : no_arg);
        report_child_error(pipefd[1], errno);
    }
    close(pipefd[1]);
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR) continue;
        perror("waitpid"); close(pipefd[0]); return 1;
    }
    int child_error = 0;
    ssize_t n;
    do { n = read(pipefd[0], &child_error, sizeof(child_error)); }
    while (n < 0 && errno == EINTR);
    close(pipefd[0]);
    if (n != 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        if (n == (ssize_t)sizeof(child_error))
            fprintf(stderr, "Launch failed: %s\n", strerror(child_error));
        else fprintf(stderr, "Launch failed before exec\n");
        return 1;
    }
    printf("Launch request started: %s\n", app->name);
    return 0;
}
int main(int argc, char **argv) {
    load_approved_apps();
    if (argc == 2 && strcmp(argv[1], "list") == 0) {
        for (size_t i = 0; i < app_count; ++i)
            printf("%s - %s\n", apps[i].id, apps[i].name);
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "search") == 0) {
        if (!*argv[2] || strlen(argv[2]) > 100) usage();
        for (size_t i = 0; i < app_count; ++i)
            if (contains_ci(apps[i].id, argv[2]) || contains_ci(apps[i].name, argv[2]))
                printf("%s - %s\n", apps[i].id, apps[i].name);
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "launch") == 0) {
        const Application *app = find_app(argv[2]);
        if (app) return launch(app, NULL);
        fprintf(stderr, "Application not approved: %s\n", argv[2]);
        return 3;
    }
    if (argc == 3 && strcmp(argv[1], "show") == 0) {
        char path[PATH_MAX];
        if (!allowed_path(argv[2], path, 1)) {
            fprintf(stderr, "Directory outside approved roots or unavailable\n");
            return 3;
        }
        return launch(find_app("thunar"), path);
    }
    if (argc == 3 && strcmp(argv[1], "open") == 0) {
        char path[PATH_MAX];
        if (!allowed_path(argv[2], path, 0)) {
            fprintf(stderr, "File outside approved roots or unavailable\n");
            return 3;
        }
        const char *ext = strrchr(path, '.');
        const char *id = NULL;
        if (ext) {
            if (!strcasecmp(ext, ".odt") || !strcasecmp(ext, ".docx") ||
                !strcasecmp(ext, ".txt") || !strcasecmp(ext, ".html") ||
                !strcasecmp(ext, ".htm") || !strcasecmp(ext, ".rtf")) id = "writer";
            else if (!strcasecmp(ext, ".ods") || !strcasecmp(ext, ".xlsx") ||
                     !strcasecmp(ext, ".csv")) id = "calc";
            else if (!strcasecmp(ext, ".odp") || !strcasecmp(ext, ".pptx")) id = "impress";
            else if (!strcasecmp(ext, ".odg")) id = "draw";
        }
        if (!id) {
            fprintf(stderr, "File extension not approved\n");
            return 3;
        }
        return launch(find_app(id), path);
    }
    usage();
    return 2;
}
