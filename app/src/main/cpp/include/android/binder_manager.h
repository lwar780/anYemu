/* Minimal NDK compat header: the NDK ships binder_ibinder.h / binder_status.h
 * but not binder_manager.h. The declared symbols are exported by libbinder_ndk. */
#pragma once
#include <android/binder_ibinder.h>
#include <android/binder_status.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

binder_exception_t AServiceManager_addService(AIBinder* binder, const char* instance);
void ABinderProcess_startThreadPool(void);
void ABinderProcess_joinThreadPool(void);
void ABinderProcess_setThreadPoolMaxThreadCount(uint32_t numThreads);

#ifdef __cplusplus
}
#endif
