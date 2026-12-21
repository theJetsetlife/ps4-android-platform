#include <fcntl.h>
#include <stdio.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/wait.h>
#include <unistd.h>

#include "probe.c"
int main(void) {
  if (getpid() != 1) return 1;
  mount("devtmpfs", "/dev", "devtmpfs", 0, 0);
  mount("proc", "/proc", "proc", 0, 0);
  mount("sysfs", "/sys", "sysfs", 0, 0);
  int d = open("/dev/ttyS0", O_RDWR);
  dup2(d, 1);
  dup2(d, 2);
  setbuf(stdout, NULL);
  puts("probe init");
  setup_bus();
  pid_t child = fork();
  CHECK(child >= 0);
  if (child == 0) {
    char* args[] = {
        "/system/bin/ndk_translation_program_runner_binfmt_misc_arm64",
        "/system/bin/smoke", "/system/bin/smoke", NULL};
    char* env[] = {
        "LD_LIBRARY_PATH=/system/lib64:/apex/com.android.runtime/lib64/bionic:/"
        "system/lib64/arm64",
        "ANDROID_ROOT=/system", "ANDROID_DATA=/data", NULL};
    execve(args[0], args, env);
    perror("exec");
    _exit(1);
  }
  serve();
  int status;
  CHECK(waitpid(child, &status, 0) == child);
  printf("probe status %x\n", status);
  fflush(stdout);
  reboot(RB_POWER_OFF);
  for (;;) pause();
}
