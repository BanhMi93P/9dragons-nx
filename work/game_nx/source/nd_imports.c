/* nd_imports.c -- fills the 6 missing UND symbols reported by tools/audit_apk.py:
 *   fseeko64, ftello64, AConfiguration_getSdkVersion, __android_log_assert,
 *   _Z27UnityGameActivityPluginLoadRN5Unity16UnityApplicationE,
 *   _Z29UnityGameActivityPluginUnloadRN5Unity16UnityApplicationE
 */
#include "nd_imports.h"
#include "debug_log.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int nd_fseeko64(FILE *stream, int64_t offset, int whence) {
  return fseeko(stream, (off_t)offset, whence);
}

static int64_t nd_ftello64(FILE *stream) {
  return (int64_t)ftello(stream);
}

static int32_t nd_AConfiguration_getSdkVersion(void *cfg) {
  (void)cfg;
  return 34; /* Android 14 / API 34 */
}

static void nd_android_log_assert(const char *cond, const char *tag, const char *fmt, ...) {
  char msg[512];
  if (fmt) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
  } else {
    snprintf(msg, sizeof(msg), "(no message)");
  }
  LOGF("ndk_assert", "[%s] Assertion failed (%s): %s",
       tag ? tag : "android", cond ? cond : "cond", msg);
  abort();
}

static void nd_UnityGameActivityPluginLoad(void *app) {
  (void)app;
  LOGI("unity", "UnityGameActivityPluginLoad -> no-op");
}

static void nd_UnityGameActivityPluginUnload(void *app) {
  (void)app;
  LOGI("unity", "UnityGameActivityPluginUnload -> no-op");
}

DynLibFunction nd_imports[] = {
  { "fseeko64", (uintptr_t)&nd_fseeko64 },
  { "ftello64", (uintptr_t)&nd_ftello64 },
  { "AConfiguration_getSdkVersion", (uintptr_t)&nd_AConfiguration_getSdkVersion },
  { "__android_log_assert", (uintptr_t)&nd_android_log_assert },
  { "_Z27UnityGameActivityPluginLoadRN5Unity16UnityApplicationE", (uintptr_t)&nd_UnityGameActivityPluginLoad },
  { "_Z29UnityGameActivityPluginUnloadRN5Unity16UnityApplicationE", (uintptr_t)&nd_UnityGameActivityPluginUnload },
};

const int nd_imports_num = (int)(sizeof(nd_imports) / sizeof(nd_imports[0]));
