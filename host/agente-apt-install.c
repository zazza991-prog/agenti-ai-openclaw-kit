#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define CONFIG "/etc/agente/approved-apps.conf"
static int valid_token(const char *s, size_t max, int kind) {
    size_t n = strlen(s);
    if (!n || n > max) return 0;
    for (size_t i=0;i<n;i++) {
        unsigned char c=(unsigned char)s[i];
        if (islower(c)||isdigit(c)||c=='-'||(kind==0&&(c=='+'||c=='.'))) continue;
        return 0;
    }
    return 1;
}
static int valid_name(const char *s) {
    size_t n=strlen(s);
    if (!n||n>80) return 0;
    for (size_t i=0;i<n;i++)
        if (!(isalnum((unsigned char)s[i])||s[i]==' '||s[i]=='-'||s[i]=='_')) return 0;
    return 1;
}
static int forbidden(const char *s) {
    static const char *deny[]={"sh","bash","dash","zsh","fish","sudo","su","pkexec","python","python3","perl","ruby","node","env","xterm","xfce4-terminal","apt","apt-get","dpkg","systemctl","vim","vi","nano","code"};
    for(size_t i=0;i<sizeof(deny)/sizeof(deny[0]);i++) if(!strcmp(s,deny[i])) return 1;
    return 0;
}
int main(int argc, char **argv) {
    if (argc!=5 || geteuid()!=0 || !getenv("SUDO_UID") || strcmp(getenv("SUDO_UID"),"1000")) {
        fprintf(stderr,"Usage: sudo -n agente-apt-install PACKAGE APP_ID NAME /usr/bin/EXECUTABLE (via OpenClaw approval)\n");
        return 2;
    }
    const char *pkg=argv[1],*id=argv[2],*name=argv[3],*path=argv[4];
    if(!valid_token(pkg,80,0)||!valid_token(id,40,1)||!valid_name(name)||
       strncmp(path,"/usr/bin/",9)||!valid_token(path+9,80,0)||
       forbidden(id)||forbidden(path+9)) { fprintf(stderr,"Invalid or forbidden application\n"); return 2; }
    struct stat st;
    if(lstat(CONFIG,&st)||!S_ISREG(st.st_mode)||st.st_uid!=0||(st.st_mode&022)) {
        fprintf(stderr,"Unsafe approval configuration\n"); return 1;
    }
    int fd=open(CONFIG,O_RDWR|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0||flock(fd,LOCK_EX)) { perror("approval config"); return 1; }
    FILE *f=fdopen(fd,"r+");
    if(!f) { perror("fdopen"); close(fd); return 1; }
    char *line=NULL; size_t cap=0;
    while(getline(&line,&cap,f)!=-1) {
        if(!strncmp(line,id,strlen(id))&&line[strlen(id)]=='|') {
            fprintf(stderr,"App ID already approved\n"); free(line); fclose(f); return 1;
        }
    }
    free(line);
    pid_t child=fork();
    if(child<0) { perror("fork"); fclose(f); return 1; }
    if(child==0) {
        char *const args[]={"apt-get","install","-y","--no-install-recommends","--",(char*)pkg,NULL};
        execv("/usr/bin/apt-get",args);
        _exit(127);
    }
    int status;
    do { if(waitpid(child,&status,0)>=0) break; if(errno!=EINTR) {perror("waitpid");fclose(f);return 1;} } while(1);
    if(!WIFEXITED(status)||WEXITSTATUS(status)!=0) {fprintf(stderr,"APT installation failed\n");fclose(f);return 1;}
    if(stat(path,&st)||!S_ISREG(st.st_mode)||st.st_uid!=0||(st.st_mode&022)||access(path,X_OK)) {
        fprintf(stderr,"Installed executable not suitable for automatic launch\n");fclose(f);return 1;
    }
    if(fseek(f,0,SEEK_END)||fprintf(f,"%s|%s|%s|-\n",id,name,path)<0||fflush(f)||fsync(fd)) {
        perror("saving approval");fclose(f);return 1;
    }
    fclose(f);
    printf("Installed and approved: %s (%s)\n",name,id);
    return 0;
}
