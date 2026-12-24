// Opens each guest camera through Camera2, streams 640x480 YUV and counts frames.
#include <camera/NdkCameraCaptureSession.h>
#include <camera/NdkCameraManager.h>
#include <dlfcn.h>
#include <media/NdkImageReader.h>
#include <stdatomic.h>
#include <stdio.h>
#include <unistd.h>

static atomic_int frames, luma, dev_err;
static void on_image(void *c, AImageReader *r) {
    (void)c;
    AImage *im = NULL;
    if (AImageReader_acquireLatestImage(r, &im) != AMEDIA_OK || !im) return;
    uint8_t *y; int n; long sum = 0;
    if (AImage_getPlaneData(im, 0, &y, &n) == AMEDIA_OK && n > 0) {
        for (int i = 0; i < n; i += 97) sum += y[i];
        atomic_store(&luma, (int)(sum / (n / 97 + 1)));
    }
    atomic_fetch_add(&frames, 1);
    AImage_delete(im);
}
static void on_disc(void *c, ACameraDevice *d) { (void)c; (void)d; atomic_store(&dev_err, -1); }
static void on_err(void *c, ACameraDevice *d, int e) { (void)c; (void)d; atomic_store(&dev_err, e); }
static void on_state(void *c, ACameraCaptureSession *s) { (void)c; (void)s; }

static void probe(ACameraManager *m, const char *id) {
    ACameraDevice *dev = NULL; AImageReader *rd = NULL; ANativeWindow *w = NULL;
    ACaptureSessionOutputContainer *outs = NULL; ACaptureSessionOutput *out = NULL;
    ACameraOutputTarget *tgt = NULL; ACaptureRequest *req = NULL; ACameraCaptureSession *ses = NULL;
    ACameraDevice_StateCallbacks dcb = {NULL, on_disc, on_err};
    ACameraCaptureSession_stateCallbacks scb = {NULL, on_state, on_state, on_state};
    AImageReader_ImageListener lis = {NULL, on_image};
    atomic_store(&frames, 0); atomic_store(&luma, -1); atomic_store(&dev_err, 0);
    int step = 1, rc;
    if ((rc = ACameraManager_openCamera(m, id, &dcb, &dev))) goto done;
    step = 2; if ((rc = AImageReader_new(640, 480, AIMAGE_FORMAT_YUV_420_888, 4, &rd))) goto done;
    AImageReader_setImageListener(rd, &lis); AImageReader_getWindow(rd, &w);
    ACaptureSessionOutputContainer_create(&outs); ACaptureSessionOutput_create(w, &out);
    ACaptureSessionOutputContainer_add(outs, out);
    step = 3; if ((rc = ACameraDevice_createCaptureRequest(dev, TEMPLATE_PREVIEW, &req))) goto done;
    ACameraOutputTarget_create(w, &tgt); ACaptureRequest_addTarget(req, tgt);
    step = 4; if ((rc = ACameraDevice_createCaptureSession(dev, outs, &scb, &ses))) goto done;
    step = 5; if ((rc = ACameraCaptureSession_setRepeatingRequest(ses, NULL, 1, &req, NULL))) goto done;
    step = 6; sleep(5);
done:
    printf("cam=%s step=%d rc=%d dev_err=%d frames=%d luma=%d\n", id, step, rc,
           atomic_load(&dev_err), atomic_load(&frames), atomic_load(&luma));
    if (ses) ACameraCaptureSession_close(ses);
    if (dev) ACameraDevice_close(dev);
    if (rd) AImageReader_delete(rd);
}
int main(void) {
    // cameraserver calls back into this process for buffers; apps get this pool for free.
    void *b = dlopen("libbinder_ndk.so", RTLD_NOW);
    void (*pool)(void) = b ? (void (*)(void))dlsym(b, "ABinderProcess_startThreadPool") : NULL;
    if (pool) pool(); else printf("no binder thread pool\n");
    ACameraManager *m = ACameraManager_create(); ACameraIdList *l = NULL;
    int rc = ACameraManager_getCameraIdList(m, &l);
    printf("list rc=%d count=%d\n", rc, l ? l->numCameras : -1); fflush(stdout);
    for (int i = 0; l && i < l->numCameras; i++) { probe(m, l->cameraIds[i]); fflush(stdout); }
    return 0;
}
