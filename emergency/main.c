#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "libc/include/purec.h"
#include "libc/include/purec/sysasm.h"
#include "libc/include/purec/abi/kernel/syscall_nr.h"

#define LINE_MAX_ARGS 64

int ls_main(int argc, char **argv);
int cat_main(int argc, char **argv);
int mount_main(int argc, char **argv);
int umount_main(int argc, char **argv);
int blkid_main(int argc, char **argv);
int fdisk_main(int argc, char **argv);
int mkinitcpio_main(int argc, char **argv);
int reboot_main(int argc, char **argv);

struct applet
{
  const char *name;
  int (*fn)(int argc, char **argv);
  const char *help;
};

static const struct applet applets[] = {
    {"ls", ls_main, "list a directory"},
    {"cat", cat_main, "print a file"},
    {"mount", mount_main, "mount a filesystem: mount -t ext2 /dev/sda2 /mnt"},
    {"umount", umount_main, "unmount a filesystem"},
    {"blkid", blkid_main, "list partitions with UUID, TYPE and LABEL"},
    {"fdisk", fdisk_main, "show or edit partition tables (fdisk -l)"},
    {"mkinitcpio", mkinitcpio_main, "rebuild the initramfs and loader entries"},
    {"reboot", reboot_main, "reboot or power off (reboot, poweroff)"},
    {"poweroff", reboot_main, 0},
};

static char root_state[256];

static void say(const char *text)
{
  (void)write(1, text, strlen(text));
}

static void attach_console(void)
{
  int fd = open("/dev/tty1", O_RDWR);
  if (fd < 0)
    fd = open("/dev/console", O_RDWR);
  if (fd < 0)
    return;
  dup2(fd, 0);
  dup2(fd, 1);
  dup2(fd, 2);
  if (fd > 2)
    close(fd);
  setsid();
  (void)pc_tty_ioctl(0, TTY_TIOCSPGRP_PID, (void *)(uintptr_t)getpid());
}

static void read_root_state(void)
{
  root_state[0] = '\0';
  int fd = open("/proc/rootfs", O_RDONLY);
  if (fd < 0)
    return;
  ssize_t n = read(fd, root_state, sizeof(root_state) - 1);
  close(fd);
  root_state[n > 0 ? n : 0] = '\0';
}

static const char *state_field(const char *key, char *out, size_t cap)
{
  size_t klen = strlen(key);
  out[0] = '\0';
  for (const char *p = root_state; *p;)
  {
    if (strncmp(p, key, klen) == 0 && p[klen] == '=')
    {
      p += klen + 1;
      size_t n = 0;
      while (p[n] && p[n] != '\n' && n + 1 < cap)
      {
        out[n] = p[n];
        n++;
      }
      out[n] = '\0';
      return out;
    }
    const char *nl = strchr(p, '\n');
    if (!nl)
      break;
    p = nl + 1;
  }
  return out;
}

static void banner(void)
{
  char status[64], uuid[64], detail[160];
  read_root_state();
  state_field("status", status, sizeof(status));
  state_field("uuid", uuid, sizeof(uuid));
  state_field("detail", detail, sizeof(detail));
  printf("\n\033[1;31mERROR:\033[0m failed to mount UUID=%s: %s\n", uuid, status);
  if (detail[0])
    printf("       %s\n", detail);
  printf("\nYou are now in the PureC OS emergency shell. Type 'help' for commands.\n"
         "Fix the problem, then type 'continue' to boot the system.\n\n");
}

static void help(void)
{
  printf("Built-in commands:\n"
         "  help                 this text\n"
         "  status               why the root filesystem was not mounted\n"
         "  continue | exit      mount the root filesystem again and boot it\n"
         "  root UUID            boot a different root filesystem, then continue\n"
         "  rescan               rescan USB disks\n"
         "  run PATH [ARGS]      run a program, e.g. run /mnt/bin/sh\n"
         "  cd DIR, pwd, echo    the usual\n"
         "  dmesg                kernel log\n");
  for (size_t i = 0; i < sizeof(applets) / sizeof(applets[0]); i++)
    if (applets[i].help)
      printf("  %-20s %s\n", applets[i].name, applets[i].help);
}

static int wait_child(pid_t pid)
{
  int status = 0;
  while (waitpid(pid, &status, 0) < 0)
    ;
  (void)pc_tty_ioctl(0, TTY_TIOCSPGRP_PID, (void *)(uintptr_t)getpid());
  return status;
}

static void run_applet(const struct applet *a, int argc, char **argv)
{
  fflush(stdout);
  pid_t pid = fork();
  if (pid < 0)
  {
    say("emergency: fork failed\n");
    return;
  }
  if (pid == 0)
  {
    (void)pc_tty_ioctl(0, TTY_TIOCSPGRP_PID, (void *)(uintptr_t)getpid());
    fflush(stdout);
    exit(a->fn(argc, argv));
  }
  (void)wait_child(pid);
}

static void run_program(int argc, char **argv)
{
  if (argc < 2)
  {
    say("usage: run PATH [ARGS]\n");
    return;
  }
  fflush(stdout);
  pid_t pid = fork();
  if (pid < 0)
  {
    say("emergency: fork failed\n");
    return;
  }
  if (pid == 0)
  {
    (void)pc_tty_ioctl(0, TTY_TIOCSPGRP_PID, (void *)(uintptr_t)getpid());
    char *envp[] = {(char *)"PATH=/mnt/usr/bin:/mnt/bin:/mnt/sbin:/bin:/sbin", (char *)"TERM=xterm", 0};
    execve(argv[1], argv + 1, envp);
    printf("emergency: cannot run %s\n", argv[1]);
    exit(127);
  }
  (void)wait_child(pid);
}

static void print_file(const char *path)
{
  int fd = open(path, O_RDONLY);
  if (fd < 0)
  {
    printf("emergency: cannot open %s\n", path);
    return;
  }
  char buf[4096];
  ssize_t n;
  while ((n = read(fd, buf, sizeof(buf))) > 0)
    (void)write(1, buf, (size_t)n);
  close(fd);
}

static void boot_root(const char *uuid)
{
  char text[256];
  int64_t r = __pc_syscall6(SYS_ROOT_RETRY, (uint64_t)(uintptr_t)uuid,
                            (uint64_t)(uintptr_t)text, sizeof(text), 0, 0, 0);
  if (r == 0)
  {
    say("emergency: root filesystem mounted, starting /sbin/init\n");
    char *argv[] = {(char *)"/sbin/init", 0};
    char *envp[] = {0};
    execve("/sbin/init", argv, envp);
    say("emergency: cannot start /sbin/init\n");
    return;
  }
  if (r == -16)
  {
    say("emergency: a root filesystem is already mounted; use 'continue' without a UUID\n");
    return;
  }
  if (r == -22)
  {
    say("emergency: that is not a valid UUID\n");
    return;
  }
  strncpy(root_state, text, sizeof(root_state) - 1);
  root_state[sizeof(root_state) - 1] = '\0';
  char status[64], detail[160];
  state_field("status", status, sizeof(status));
  state_field("detail", detail, sizeof(detail));
  printf("emergency: still cannot boot: %s%s%s\n", status, detail[0] ? ": " : "", detail);
}

static int split(char *line, char **argv)
{
  int argc = 0;
  char *p = line;
  while (*p && argc < LINE_MAX_ARGS - 1)
  {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
      p++;
    if (!*p)
      break;
    char quote = 0;
    if (*p == '"' || *p == '\'')
      quote = *p++;
    argv[argc++] = p;
    while (*p && (quote ? *p != quote : (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')))
      p++;
    if (*p)
      *p++ = '\0';
  }
  argv[argc] = 0;
  return argc;
}

static void execute(int argc, char **argv)
{
  const char *cmd = argv[0];
  if (!strcmp(cmd, "help") || !strcmp(cmd, "?"))
    help();
  else if (!strcmp(cmd, "status"))
    banner();
  else if (!strcmp(cmd, "continue") || !strcmp(cmd, "exit"))
    boot_root(0);
  else if (!strcmp(cmd, "root"))
  {
    if (argc < 2)
      say("usage: root UUID\n");
    else
      boot_root(strncmp(argv[1], "UUID=", 5) == 0 ? argv[1] + 5 : argv[1]);
  }
  else if (!strcmp(cmd, "rescan"))
  {
    int64_t n = __pc_syscall6(SYS_USB_RESCAN, 0, 0, 0, 0, 0, 0);
    printf("rescan: %lld new USB disk(s)\n", (long long)(n > 0 ? n : 0));
  }
  else if (!strcmp(cmd, "run"))
    run_program(argc, argv);
  else if (!strcmp(cmd, "cd"))
  {
    if (chdir(argc > 1 ? argv[1] : "/") < 0)
      printf("cd: %s: no such directory\n", argc > 1 ? argv[1] : "/");
  }
  else if (!strcmp(cmd, "pwd"))
  {
    char cwd[256];
    printf("%s\n", getcwd(cwd, sizeof(cwd)) ? cwd : "?");
  }
  else if (!strcmp(cmd, "echo"))
  {
    for (int i = 1; i < argc; i++)
      printf("%s%s", argv[i], i + 1 < argc ? " " : "");
    printf("\n");
  }
  else if (!strcmp(cmd, "dmesg"))
    print_file("/dmesg.txt");
  else
  {
    for (size_t i = 0; i < sizeof(applets) / sizeof(applets[0]); i++)
      if (!strcmp(cmd, applets[i].name))
      {
        run_applet(&applets[i], argc, argv);
        return;
      }
    printf("%s: unknown command, type 'help'\n", cmd);
  }
}

int main(void)
{
  attach_console();
  banner();
  char line[512];
  char *argv[LINE_MAX_ARGS];
  for (;;)
  {
    printf("[rootfs \033[1;31memergency\033[0m]# ");
    fflush(stdout);
    if (!fgets(line, sizeof(line), stdin))
    {
      clearerr(stdin);
      continue;
    }
    int argc = split(line, argv);
    if (argc)
      execute(argc, argv);
  }
}
