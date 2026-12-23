0;
}
#include <stddef.h>

typedef struct {
    int type, req_id, priority, msg_id, target_id, user_id;
    int unk1, unk2, app_id, error_num, unk3;
    char use_icon_image_uri;
    char message[1024];
    char icon_uri[1024];
    char unk[1024];
} notify_request_t;

int sceKernelSendNotificationRequest(int, notify_request_t*, size_t, int);

static void my_strcpy(char *dst, const char *src) {
    while ((*dst++ = *src++));
}

int main(void) {
    notify_request_t req = {0};
    req.type = 0;
    req.use_icon_image_uri = 1;
    my_strcpy(req.message, "Hello from my payload!");
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
    return 0;
}
