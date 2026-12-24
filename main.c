#include <stdarg.h>
#include <stdio.h>

typedef struct {
  char unused[45];
  char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);

int main(void) {
  notify_request_t req = {0};
  snprintf(req.message, sizeof req.message, "مرحباً من PS4!");
  return sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
}
