#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>

// سلسلة نصية مميزة يستبدلها سكربت البايثون بعنوان IP الكمبيوتر
volatile char SERVER_IP[32] = "MAGIC_IP_HERE__";
#define SERVER_PORT 9022

#define ORBIS_SYSMODULE_INTERNAL_BGFT 0x8000002A
#define ORBIS_SYSMODULE_INTERNAL_APPINSTUTIL 0x80000014
#define ORBIS_BGFT_TASK_OPT_DISABLE_CDN_CHECK 0x00010000

// تعريف الهياكل (Structs) يدوياً لتوافق النظام
typedef struct {
    void *heap;
    size_t heapSize;
} OrbisBgftInitParams;

typedef struct {
    int userId;
    int entitlementType;
    const char *id;
    const char *contentUrl;
    const char *contentExUrl;
    const char *contentName;
    const char *iconPath;
    const char *skuId;
    int option;
    const char *playgoScenarioId;
    const char *releaseDate;
    const char *packageType;
    const char *packageSubType;
    uint64_t packageSize;
} OrbisBgftDownloadParam;

typedef struct __attribute__((packed)) {
    char content_id[48];
    char title[128];
    char url[512];
    uint64_t size;
} PkgInstallRequest;

// مؤشرات الدوال (Function Pointers)
int (*sceAppInstUtilInitialize)(void);
int (*sceBgftServiceIntInit)(OrbisBgftInitParams *params);
int (*sceBgftServiceIntDownloadRegisterTaskByStorageEx)(OrbisBgftDownloadParam *param, int *taskId);
int (*sceBgftServiceDownloadStartTask)(int taskId);

void notify(const char *message) {
    OrbisNotificationRequest req;
    memset(&req, 0, sizeof(req));
    req.type = 0;
    req.useIconImageUri = 1;
    req.targetId = -1;
    snprintf(req.message, sizeof(req.message), "%s", message);
    snprintf(req.iconUri, sizeof(req.iconUri), "cxml://psnotification/tex_icon_system");
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

int init_bgft_dynamic(void) {
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_APPINSTUTIL);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_BGFT);

    int appInstMod = sceKernelLoadStartModule("/system/common/lib/libSceAppInstUtil.sprx", 0, NULL, 0, NULL, NULL);
    int bgftMod = sceKernelLoadStartModule("/system/common/lib/libSceBgft.sprx", 0, NULL, 0, NULL, NULL);

    if (appInstMod < 0 || bgftMod < 0) return -1;

    sceKernelDlsym(appInstMod, "sceAppInstUtilInitialize", (void **)&sceAppInstUtilInitialize);
    sceKernelDlsym(bgftMod, "sceBgftServiceIntInit", (void **)&sceBgftServiceIntInit);
    sceKernelDlsym(bgftMod, "sceBgftServiceIntDownloadRegisterTaskByStorageEx", (void **)&sceBgftServiceIntDownloadRegisterTaskByStorageEx);
    sceKernelDlsym(bgftMod, "sceBgftServiceDownloadStartTask", (void **)&sceBgftServiceDownloadStartTask);

    if (!sceAppInstUtilInitialize || !sceBgftServiceIntInit || !sceBgftServiceIntDownloadRegisterTaskByStorageEx || !sceBgftServiceDownloadStartTask) {
        return -2;
    }

    sceAppInstUtilInitialize();

    OrbisBgftInitParams bgftInit;
    memset(&bgftInit, 0, sizeof(bgftInit));
    bgftInit.heapSize = 1 * 1024 * 1024;
    bgftInit.heap = malloc(bgftInit.heapSize);

    return sceBgftServiceIntInit(&bgftInit);
}

int main(void) {
    if (init_bgft_dynamic() != 0) {
        notify("Failed to init BGFT!");
        return -1;
    }

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    inet_pton(AF_INET, (const char *)SERVER_IP, &server_addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        notify("Cannot connect to PC Server!");
        close(sock);
        return -1;
    }

    PkgInstallRequest pkgReq;
    memset(&pkgReq, 0, sizeof(pkgReq));

    int received = 0;
    while (received < sizeof(PkgInstallRequest)) {
        int r = recv(sock, ((char *)&pkgReq) + received, sizeof(PkgInstallRequest) - received, 0);
        if (r <= 0) break;
        received += r;
    }
    close(sock);

    if (received != sizeof(PkgInstallRequest)) {
        notify("Invalid PKG data received!");
        return -1;
    }

    OrbisBgftDownloadParam downloadParam;
    memset(&downloadParam, 0, sizeof(downloadParam));
    downloadParam.entitlementType = 5;
    downloadParam.id = pkgReq.content_id;
    downloadParam.contentUrl = pkgReq.url;
    downloadParam.contentName = pkgReq.title;
    downloadParam.iconPath = "";
    downloadParam.playgoScenarioId = "0";
    downloadParam.option = ORBIS_BGFT_TASK_OPT_DISABLE_CDN_CHECK;
    downloadParam.packageSize = pkgReq.size;

    int taskId = -1;
    int ret = sceBgftServiceIntDownloadRegisterTaskByStorageEx(&downloadParam, &taskId);

    if (ret == 0 && taskId >= 0) {
        sceBgftServiceDownloadStartTask(taskId);
        notify("PKG Added to Downloads!");
    } else {
        char err[64];
        snprintf(err, sizeof(err), "BGFT Error: 0x%08X", ret);
        notify(err);
    }

    return 0;
}
