#define LOG
#define STORE "/root/yf/store"
#include "../src/server.h"
static void say(const char *f, ...) { struct timeval t; va_list a; gettimeofday(&t, 0); fprintf(stderr, "%ld.%02ld ", (long)t.tv_sec % 10000, (long)t.tv_usec / 10000); va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
static void offline(void) { say("offline"); }
int main(int c, char **v) { if (c > 2) strcpy(lang, v[2]); if (!server_start(atoi(v[1]))) return 1; say("port %d", port); sleep(c > 3 ? atoi(v[3]) : 60); return 0; }
