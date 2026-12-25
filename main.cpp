#include <orbis/libkernel.h>
#include <orbis/UserService.h>
#include <orbis/SystemService.h>
#include <orbis/Bgft.h>
#include <orbis/AppInstUtil.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

static constexpr const char* TEST_CONTENT_ID = "IV0000-AZIF00001_00-PS4VIBE000000000";
static constexpr uint64_t    TEST_PKG_SIZE   = 6619136;
static constexpr const char* TEST_PKG_TYPE   = "PS4GD";
static constexpr uint32_t    BGFT_HEAP_SIZE  = 0x100000;

static FILE* g_logFile = nullptr;

static void openLog() {
    const char* paths[] = {
        "/data/bgft_test.log",
        "/user/data/bgft_test.log",
        "/mnt/usb0/bgft_test.log",
        "/tmp/bgft_test.log"
    };
    for (const char* path : paths) {
        g_logFile = fopen(path, "w");
        if (g_logFile) {
            fprintf(g_logFile, "[INIT] Log opened at: %s\n", path);
            fflush(g_logFile);
            return;
        }
    }
}

static void logMsg(const char* fmt, ...) {
    if (!g_logFile) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(g_logFile, fmt, args);
    va_end(args);
    fputc('\n', g_logFile);
    fflush(g_logFile);
}

static bool readTargetUrl(char* outBuf, size_t outSize) {
    const char* paths[] = {
        "/data/bgft_url.txt",
        "/mnt/usb0/bgft_url.txt"
    };
    for (const char* path : paths) {
        FILE* f = fopen(path, "r");
        if (!f) continue;
        if (fgets(outBuf, static_cast<int>(outSize), f)) {
            fclose(f);
            size_t len = strlen(outBuf);
            while (len > 0 && (outBuf[len - 1] == '\n' || outBuf[len - 1] == '\r' ||
                               outBuf[len - 1] == ' '  || outBuf[len - 1] == '\t')) {
                outBuf[--len] = '\0';
            }
            if (len > 0) {
                logMsg("[URL] Loaded from %s: %s", path, outBuf);
                return true;
            }
        } else {
            fclose(f);
        }
    }
    return false;
}

int main() {
    openLog();
    logMsg("=== BGFT Phase 1 PoC Start ===");

    int32_t ret = sceSystemServiceHideSplashScreen();
    logMsg("[1] sceSystemServiceHideSplashScreen: 0x%08X", static_cast<uint32_t>(ret));

    int32_t modAppInst = sceKernelLoadStartModule("/system/common/lib/libSceAppInstUtil.sprx", 0, nullptr, 0, nullptr, nullptr);
    logMsg("[2a] Load libSceAppInstUtil.sprx: 0x%08X", static_cast<uint32_t>(modAppInst));

    int32_t modBgft = sceKernelLoadStartModule("/system/common/lib/libSceBgft.sprx", 0, nullptr, 0, nullptr, nullptr);
    logMsg("[2b] Load libSceBgft.sprx: 0x%08X", static_cast<uint32_t>(modBgft));

    OrbisUserServiceInitializeParams userParams = {};
    userParams.priority = ORBIS_KERNEL_PRIO_FIFO_NORMAL;
    ret = sceUserServiceInitialize(&userParams);
    logMsg("[3a] sceUserServiceInitialize: 0x%08X", static_cast<uint32_t>(ret));
    if (ret < 0 && static_cast<uint32_t>(ret) != 0x80960002) {
        logMsg("[ERR] Fatal UserService init failure");
        goto cleanup_exit;
    }

    int32_t userId = -1;
    ret = sceUserServiceGetForegroundUser(&userId);
    logMsg("[3b] sceUserServiceGetForegroundUser: 0x%08X (userId=0x%08X)", static_cast<uint32_t>(ret), static_cast<uint32_t>(userId));

    ret = sceAppInstUtilInitialize();
    logMsg("[4] sceAppInstUtilInitialize: 0x%08X", static_cast<uint32_t>(ret));

    OrbisBgftInitParams initParams = {};
    initParams.heapSize = BGFT_HEAP_SIZE;
    initParams.heap = static_cast<uint8_t*>(malloc(initParams.heapSize));
    if (!initParams.heap) {
        logMsg("[ERR] Failed to allocate 1 MiB BGFT heap");
        goto cleanup_appinst;
    }
    memset(initParams.heap, 0, initParams.heapSize);

    ret = sceBgftServiceIntInit(&initParams);
    logMsg("[5] sceBgftServiceIntInit: 0x%08X", static_cast<uint32_t>(ret));
    if (ret < 0) {
        logMsg("[ERR] BGFT init failed");
        goto cleanup_heap;
    }

    char urlBuf[1024] = {};
    if (!readTargetUrl(urlBuf, sizeof(urlBuf))) {
        logMsg("[ERR] No URL found in /data/bgft_url.txt or /mnt/usb0/bgft_url.txt");
        goto cleanup_bgft;
    }

    {
        OrbisBgftDownloadParam downloadParams = {};
        downloadParams.userId           = userId;
        downloadParams.entitlementType  = 5;
        downloadParams.id               = TEST_CONTENT_ID;
        downloadParams.contentUrl       = urlBuf;
        downloadParams.contentExUrl     = nullptr;
        downloadParams.contentName      = "BGFT Phase 1 Test";
        downloadParams.iconPath         = "";
        downloadParams.skuId            = "";
        downloadParams.option           = ORBIS_BGFT_TASK_OPT_DISABLE_CDN_QUERY_PARAM;
        downloadParams.playgoScenarioId = "0";
        downloadParams.releaseDate      = "";
        downloadParams.packageType      = TEST_PKG_TYPE;
        downloadParams.packageSubType   = "";
        downloadParams.packageSize      = TEST_PKG_SIZE;

        OrbisBgftTaskId taskId = ORBIS_BGFT_INVALID_TASK_ID;
        ret = sceBgftServiceIntDownloadRegisterTask(&downloadParams, &taskId);
        logMsg("[7a] sceBgftServiceIntDownloadRegisterTask: 0x%08X (taskId=0x%08X)", static_cast<uint32_t>(ret), static_cast<uint32_t>(taskId));

        if (ret >= 0 && taskId != ORBIS_BGFT_INVALID_TASK_ID) {
            ret = sceBgftServiceDownloadStartTask(taskId);
            logMsg("[7b] sceBgftServiceDownloadStartTask: 0x%08X", static_cast<uint32_t>(ret));

            for (int i = 1; i <= 10; ++i) {
                sleep(1);
                alignas(8) uint8_t progressBuf[256] = {};
                auto* progress = reinterpret_cast<OrbisBgftTaskProgress*>(progressBuf);
                ret = sceBgftServiceDownloadGetProgress(taskId, progress);
                logMsg("[8.%02d] GetProgress: 0x%08X | bits=0x%08X err=0x%08X len=%llu/%llu total=%llu/%llu idx=%u/%u rest=%u/%u prep=%u%% copy=%u%%",
                       i,
                       static_cast<uint32_t>(ret),
                       progress->bits,
                       static_cast<uint32_t>(progress->errorResult),
                       static_cast<unsigned long long>(progress->transferred),
                       static_cast<unsigned long long>(progress->length),
                       static_cast<unsigned long long>(progress->transferredTotal),
                       static_cast<unsigned long long>(progress->lengthTotal),
                       progress->numIndex,
                       progress->numTotal,
                       progress->restSec,
                       progress->restSecTotal,
                       progress->preparingPercent,
                       progress->localCopyPercent);
            }
        }
    }

cleanup_bgft:
    ret = sceBgftServiceIntTerm();
    logMsg("[9a] sceBgftServiceIntTerm: 0x%08X", static_cast<uint32_t>(ret));

cleanup_heap:
    free(initParams.heap);

cleanup_appinst:
    ret = sceAppInstUtilTerminate();
    logMsg("[9b] sceAppInstUtilTerminate: 0x%08X", static_cast<uint32_t>(ret));

cleanup_exit:
    logMsg("=== BGFT Phase 1 PoC End ===");
    if (g_logFile) {
        fclose(g_logFile);
        g_logFile = nullptr;
    }

    sceSystemServiceLoadExec("exit", nullptr);
    return 0;
}
