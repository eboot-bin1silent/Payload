/* المرحلة 3: إرسال اللعبة المفتوحة إلى الموقع */
#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ps4/kernel.h>

#include "certs.h"

typedef struct {
  char unused[45];
  char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);

static void notify(const char *fmt, ...) {
  notify_request_t req = {0};
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(req.message, sizeof req.message, fmt, ap);
  va_end(ap);
  sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
}

/* ---- الإرسال إلى الموقع عبر HTTPS بمكتبات الجهاز ---- */
#define SITE "https://silent.silnthk.workers.dev"

int sceNetInit(void);
int sceNetPoolCreate(const char *, int, int);
int sceSslInit(size_t);
int sceHttpInit(int, int, size_t);
int sceHttpCreateTemplate(int, const char *, int, int);
int sceHttpCreateConnectionWithURL(int, const char *, int);
int sceHttpCreateRequestWithURL(int, int, const char *, uint64_t);
int sceHttpAddRequestHeader(int, const char *, const char *, uint32_t);
int sceHttpSendRequest(int, const void *, size_t);
int sceHttpGetStatusCode(int, int *);
int sceHttpDeleteRequest(int);
int sceHttpDeleteConnection(int);
int sceHttpsGetSslError(int, int *, unsigned int *);

/* سجل الأخطاء: /data/silent.log */
static void logline(const char *fmt, ...) {
  FILE *f = fopen("/data/silent.log", "a");
  va_list ap;
  if (!f) return;
  va_start(ap, fmt);
  vfprintf(f, fmt, ap);
  va_end(ap);
  fputc('\n', f);
  fclose(f);
}

typedef struct {
  char *ptr;
  size_t size;
} ssl_data_t;

int sceHttpsLoadCert(int, int, const ssl_data_t **, const ssl_data_t *, const ssl_data_t *);

/* نضيف الشهادات التي لا يعرفها الجهاز، ويبقى التحقق مفعلا */
static void load_certs(int http) {
  static ssl_data_t data[CA_COUNT];
  static const ssl_data_t *list[CA_COUNT];
  size_t i;
  int ret, ok = 0;
  for (i = 0; i < CA_COUNT; i++) {
    data[i].ptr = CA_PEM[i];
    data[i].size = strlen(CA_PEM[i]);
    list[i] = &data[i];
    /* واحدة في كل مرة، حتى لا تمنع شهادة مرفوضة البقية */
    if ((ret = sceHttpsLoadCert(http, 1, &list[i], 0, 0)) >= 0) ok++;
    else logline("cert %d failed 0x%08X", (int)i, (unsigned)ret);
  }
  logline("certs loaded: %d of %d", ok, (int)CA_COUNT);
}

static int http_template;
static char auth[256];

static int http_setup(void) {
  int pool, ssl, http;
  sceNetInit();
  if ((pool = sceNetPoolCreate("silent", 32 * 1024, 0)) < 0) return pool;
  if ((ssl = sceSslInit(256 * 1024)) < 0) return ssl;
  if ((http = sceHttpInit(pool, ssl, 256 * 1024)) < 0) return http;
  load_certs(http);
  http_template = sceHttpCreateTemplate(http, "Mozilla/5.0 SilentPS4", 2, 1);
  return http_template;
}

/* يعيد رمز HTTP، أو رقما سالبا إذا فشل الاتصال */
static int post_data(const char *url, const char *type, const void *body, size_t len) {
  int conn, req, ret, status = 0;
  if ((conn = sceHttpCreateConnectionWithURL(http_template, url, 0)) < 0) return conn;
  if ((req = sceHttpCreateRequestWithURL(conn, 1, url, len)) < 0) {
    sceHttpDeleteConnection(conn);
    return req;
  }
  sceHttpAddRequestHeader(req, "Authorization", auth, 0);
  sceHttpAddRequestHeader(req, "Content-Type", type, 0);
  ret = sceHttpSendRequest(req, body, len);
  if (ret < 0) {
    int ssl = 0;
    unsigned int detail = 0;
    sceHttpsGetSslError(req, &ssl, &detail);
    logline("send failed 0x%08X ssl 0x%08X detail 0x%X", (unsigned)ret, (unsigned)ssl, detail);
  }
  if (ret >= 0) ret = sceHttpGetStatusCode(req, &status);
  sceHttpDeleteRequest(req);
  sceHttpDeleteConnection(conn);
  return ret < 0 ? ret : status;
}

static int post(const char *body) {
  return post_data(SITE "/update", "application/json", body, strlen(body));
}

/* يرفع أيقونة اللعبة ويعيد 1 إذا نجح */
static int upload_icon(const char *id) {
  static unsigned char png[2000000];
  char path[128], url[160];
  FILE *f;
  size_t n;
  int code;
  snprintf(path, sizeof path, "/user/appmeta/%s/icon0.png", id);
  if (!(f = fopen(path, "rb"))) {
    snprintf(path, sizeof path, "/system_data/priv/appmeta/%s/icon0.png", id);
    if (!(f = fopen(path, "rb"))) {
      logline("no icon for %s", id);
      return 0;
    }
  }
  n = fread(png, 1, sizeof png, f);
  fclose(f);
  snprintf(url, sizeof url, SITE "/icon/%s.png", id);
  code = post_data(url, "image/png", png, n);
  logline("icon %s: %d bytes, result %d", id, (int)n, code);
  return code == 200;
}

/* المفتاح في ملف على الجهاز، وليس داخل البرنامج */
static int read_key(void) {
  char key[200] = "";
  FILE *f = fopen("/data/silent.conf", "r");
  if (!f) return 0;
  if (!fgets(key, sizeof key, f)) key[0] = 0;
  fclose(f);
  key[strcspn(key, "\r\n \t")] = 0;
  snprintf(auth, sizeof auth, "Bearer %s", key);
  return key[0] != 0;
}

/* اسم اللعبة من ملف param.sfo */
static void game_name(const char *id, char *name, size_t max) {
  static unsigned char b[16384];
  char path[128];
  FILE *f;
  size_t n, i;
  uint32_t keys, data, count;

  snprintf(name, max, "%s", id);
  snprintf(path, sizeof path, "/system_data/priv/appmeta/%s/param.sfo", id);
  if (!(f = fopen(path, "rb"))) {
    snprintf(path, sizeof path, "/user/appmeta/%s/param.sfo", id);
    if (!(f = fopen(path, "rb"))) return;
  }
  n = fread(b, 1, sizeof b - 1, f);
  fclose(f);
  b[n] = 0;
  if (n < 20 || memcmp(b, "\0PSF", 4)) return;
  memcpy(&keys, b + 8, 4);
  memcpy(&data, b + 12, 4);
  memcpy(&count, b + 16, 4);
  for (i = 0; i < count && 36 + i * 16 <= n; i++) {
    uint16_t k;
    uint32_t off;
    memcpy(&k, b + 20 + i * 16, 2);
    memcpy(&off, b + 32 + i * 16, 4);
    if (keys + k + 6 <= n && data + off < n && !strcmp((char *)b + keys + k, "TITLE")) {
      snprintf(name, max, "%s", (char *)b + data + off);
      return;
    }
  }
}

static int send_game(const char *name, const char *id) {
  static char with_icon[10];
  char safe[128], image[128] = "", body[480];
  size_t j = 0;
  for (; *name && j < sizeof safe - 2; name++) {
    if (*name == '"' || *name == '\\') safe[j++] = '\\';
    if ((unsigned char)*name >= 32) safe[j++] = *name;
  }
  safe[j] = 0;
  if (!strcmp(with_icon, id) || upload_icon(id)) {
    strcpy(with_icon, id);
    snprintf(image, sizeof image, ",\"image_url\":\"" SITE "/icon/%s.png\"", id);
  }
  snprintf(body, sizeof body,
           "{\"name\":\"%s\",\"platform\":\"ps4\",\"timer\":\"elapsed\",\"minutes\":0,\"ttl\":720%s}", safe, image);
  return post(body);
}

/* منع تشغيل نسختين: نحجز منفذا محليا داخل الجهاز فقط */
static int single_instance(void) {
  struct sockaddr_in a;
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_port = htons(47123);
  a.sin_addr.s_addr = inet_addr("127.0.0.1");
  return fd >= 0 && !bind(fd, (struct sockaddr *)&a, sizeof a) && !listen(fd, 1);
}

/* يعيد 1 إذا وجد لعبة، 0 إذا لا توجد، -1 إذا تعذرت القراءة */
static int find_game(char *id) {
  DIR *d = opendir("/mnt/sandbox");
  struct dirent *e;
  if (!d) return -1;
  id[0] = 0;
  while ((e = readdir(d))) {
    if (!strncmp(e->d_name, "CUSA", 4) && strlen(e->d_name) >= 9) {
      memcpy(id, e->d_name, 9);
      id[9] = 0;
      break;
    }
  }
  closedir(d);
  return id[0] != 0;
}

int main(void) {
  char id[10], sent[10] = "", seen[10] = "", name[128];
  struct stat st;
  unsigned long root;
  time_t last_send = 0, last_try = 0;
  int code, err = 0;

  if (!single_instance()) {
    notify("Silent Status: already running");
    return 0;
  }
  /* الخروج من العزل حتى نرى مجلدات النظام */
  if ((root = kernel_get_proc_rootdir(1))) {
    kernel_set_proc_rootdir(getpid(), root);
    kernel_set_proc_jaildir(getpid(), root);
  }
  if (!read_key()) {
    notify("Silent Status: missing key in /data/silent.conf");
    return 1;
  }
  if ((code = http_setup()) < 0) {
    notify("Silent Status: HTTP init failed 0x%08X", (unsigned)code);
    return 1;
  }
  unlink("/data/silent.stop");
  unlink("/data/silent.log");
  logline("started v4");
  notify("Silent Status: ready v4");

  while (stat("/data/silent.stop", &st)) {
    if (find_game(id) < 0) {
      notify("Silent Status: cannot read /mnt/sandbox");
      return 1;
    }
    if (strcmp(id, seen)) {
      /* تغيرت اللعبة: نبلغ عنها ونحاول فورا */
      strcpy(seen, id);
      logline("game: %s", id[0] ? id : "none");
      if (id[0]) notify("Silent Status: detected %s", id);
      err = 0;
      last_try = 0;
    }
    /* بعد الفشل نعيد المحاولة كل 30 ثانية، ونستمر في مراقبة اللعبة */
    if (!err || time(0) - last_try >= 30) {
      code = 0;
      if (sent[0] && strcmp(id, sent)) {
        if ((code = post("{\"state\":\"stopped\"}")) == 200) {
          sent[0] = 0;
          notify("Silent Status: card stopped");
        }
      }
      if ((!code || code == 200) && id[0] && (!sent[0] || time(0) - last_send >= 300)) {
        game_name(id, name, sizeof name);
        if ((code = send_game(name, id)) == 200) {
          if (!sent[0]) notify("Silent Status: %s", name);
          strcpy(sent, id);
          last_send = time(0);
        }
      }
      if (code) {
        last_try = time(0);
        logline("result: %d (0x%08X)", code, (unsigned)code);
        if (code != 200 && code != err) {
          if (code < 0) notify("Silent Status: connection error 0x%08X", (unsigned)code);
          else notify("Silent Status: site answered %d", code);
        }
        err = code == 200 ? 0 : code;
      }
    }
    sleep(5);
  }
  if (sent[0]) post("{\"state\":\"stopped\"}");
  unlink("/data/silent.stop");
  notify("Silent Status: stopped");
  return 0;
}
