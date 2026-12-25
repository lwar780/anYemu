# Kumquat (GPU server) memory: where the ~570 MB goes (scout report)

Scout: KumquatMemory, read-only trace of gfxstream/kumquat resource lifetimes. No code changed.

Using `superpowers:systematic-debugging` to trace every memory holder and verify lifetime/error paths against the code. I changed nothing.

## Source note

The repo contains only rutabaga/gfxstream **patches**, not full sources. I used the matching local checkouts present on disk for the unpatched implementation:

- gfxstream: `/private/tmp/gfxstream_src/`
- upstream kumquat server: `/private/tmp/rutabaga_check_git_91605/kumquat/server/src/kumquat_gpu/mod.rs` (extracted blob; `/private/tmp/kumquat_gpu_upstream.rs`)

## 1. What the server keeps per guest resource

A `ResourceCreate3d` (gralloc service in `07-gralloc-service.patch:294-307`, or GPU-socket path in upstream kumquat `kumquat_gpu/mod.rs:263-295`) creates **three full-size copies** plus metadata:

| Holder | Where | Size | Notes |
|---|---|---|---|
| **ColorBuffer / Vk image or buffer memory** | `VkEmulation::mColorBuffers` / `mBuffers` (`vk_common_operations.h:670-680`), created via `createColorBufferWithResourceHandleLocked` (`frame_buffer.cpp:2153-2189`) | `width × height × bpp`, full buffer | In Android AHB mode the backing is an `AHardwareBuffer`; gfxstream stores its `ExternalHandleInfo.handle` and releases it in `freeExternalMemoryLocked` (`vk_common_operations.cpp:2414-2455`). |
| **Shared-memory shadow fd + server mapping** | kumquat patch `07-gralloc-service.patch:294-307`: `SharedMemory::new("gralloc"/"rutabaga_server", size)`, `MemoryMapping::from_safe_descriptor`, stored in `KumquatGpuResource.mapping` (`:310-313`) | full buffer | The fd is sent to the guest (`:118`); pages are lazy until guest mmaps/locks or the server touches the mapping. |
| **gfxstream per-resource linear staging buffer (`mLinear`)** | `virtio_gpu_resource.cpp:309-325`: `AttachIov()` does `mLinear.resize(linearSize, 0)` | full buffer | Triggered by `attach_backing(resource_id, vecs)` (`07-gralloc-service.patch:307`; upstream kumquat `:288`). This is a real `std::vector<char>` that is **zero-initialized immediately**, so it faults the entire buffer into the server heap. |
| **Auxiliary AHB refs for display** | `gpu_presenter.cpp:230-255`, `gfxstream 02-tawc-lookup-ahb.patch:40-71` | up to 8 buffers | `tawc_gfxstream_lookup_ahb` calls `AHardwareBuffer_acquire` (`patch:69`); presenter caches AHBs in `buffers_` and releases only on LRU eviction (>8) or `disconnect()`/`drop_sockets` (`gpu_presenter.cpp:250-253,284-293`). |
| **Global gfxstream staging buffer** | `vk_common_operations.h:646-668`, created at `vk_common_operations.cpp:1626-1631` | **128 MB fixed** | `kDefaultStagingBufferSize = 128 MiB`, host-visible Vulkan VkBuffer mapped at GPU init. |
| **Transfer command buffers** | `vk_common_operations.cpp:4697-4754` (`mTransferQueueCommandBufferPool`) | small, grows with concurrent transfers | VkCommandBuffer + VkFence per outstanding transfer; trimmed only by fence reuse. |
| **Guest Vulkan decoder objects** | `vk_decoder_global_state.cpp:10353-10378`: `mMemoryInfo`, `mImageInfo`, `mBufferInfo`, etc. | guest allocation sizes | Guest `vkAllocateMemory` / `vkCreateImage` forwarded over the command stream create host VkDeviceMemory/images. Freed only by guest `vkFreeMemory`/destroy calls (`:6408-6416`), or global `VkDecoderGlobalState::reset()` at shutdown (`:10496-10499`, called from `frame_buffer.cpp:1652`). |
| **Command rings** | `virtio_gpu_frontend.cpp:575-580` advertises ringSize=12288 / bufferSize=1 MiB | guest-side | The rings are guest memory, not a large server-side allocation. Server has one global command buffer + fence, plus the transfer pool. |

For blob resources (`ResourceCreateBlob`, upstream `kumquat_gpu/mod.rs:419-476`), kumquat stores `mapping: None`; the guest Vulkan memory is handled by gfxstream blobs / `VkDecoderGlobalState`, still only released by explicit guest frees.

## 2. Lifetime trace

- **Gralloc resources are tied to a per-buffer lifetime socket.**
  - `gralloc_gpu.c:424-430` closes both `bufferFd` and `refcountFd` on free; the `refcountFd` is the other end of the `GrallocLifetime` `UnixStream::pair` (`07-gralloc-service.patch:109-118`).
  - When the last guest copy closes, kumquat sees `GrallocLifetime` and calls `gralloc_free`, which does `detach_backing()` then `unref_resource()` (`07-gralloc-service.patch:194-201,318-325`).
  - This path is correct for gralloc buffers: a dead guest process closes its descriptors, so the kernel closes the lifetime socket and the resource is eventually freed. The caveat is that gfxstream uses a global `setGuestManagedColorBufferLifetime(true)` (`virtio_gpu_resource.cpp:155`), which disables the host’s process-death ColorBuffer cleanup (`frame_buffer.cpp:2504-2520`) for all ColorBuffers; gralloc therefore depends entirely on the lifetime fd path.

- **GPU-socket (`gsl`/gfxstream-vk) resources are NOT cleaned when the connection closes.**
  - `KumquatGpuConnection` contains only `stream` (`upstream kumquat_gpu/mod.rs:70-72`); there is no `Drop` implementation and no per-connection resource list.
  - `KumquatGpu.resources` is a global map (`:101-106`). The only normal removal for GPU-socket resources is the guest sending `CtxDetachResource` and the set becoming empty (`:228-248`).
  - `CtxDestroy` only calls `rutabaga.destroy_context(ctx_id)` (`:220-222`); it does not remove resources from `KumquatGpu.resources`, and gfxstream’s `VirtioGpuContext::Destroy()` only calls `cleanupProcGLObjects()` (`virtio_gpu_context.cpp:46-48`), which is skipped for ColorBuffers because of `m_guestManagedColorBufferLifetime`.
  - `VirtioGpuFrontend::destroyVirtioGpuObjects()` — which unrefs resources and destroys contexts — is called only from `VirtioGpuFrontend::teardown()` (`virtio_gpu_frontend.cpp:138-139,912-945`), i.e. at `stream_renderer_teardown()` (`virtio_gpu_gfxstream_renderer.cpp:815-817`), which kumquat never calls while running.
  - The comment in `02-keep-server-alive-on-client-error.patch:16-18` saying “resources die through `o.remove_entry()` → `KumquatGpuConnection::Drop`” is therefore not true for the actual upstream `KumquatGpuConnection`: dropping the connection only closes the stream fd. Guest process exit/crash or a dropped connection leaves its contexts, resources, ColorBuffers, shm mappings, `mLinear` buffers, and `VkDecoderGlobalState` objects alive.
  - Same for Vk objects created over the command stream: there is no per-context/per-connection cleanup of `VkDecoderGlobalState::mMemoryInfo/mImageInfo/mBufferInfo`; only guest `vkFreeMemory`/destroy commands or full teardown clear them (`vk_decoder_global_state.cpp:6408-6416,10496-10499`).

- **GpuPresenter cache is released only on eviction or GPU-server disconnect.**
  - `buffers_` keeps up to `kMaxBuffers = 8` (`gpu_presenter.cpp:26,250-254`); entries are for resource IDs that are never reused (header comment `gpu_presenter.h:61-62`).
  - `drop_buffers()` runs only from `disconnect()` (`gpu_presenter.cpp:284-293`), which happens on socket error or `reset()`/guest restart (`display_bridge.cpp:106-112`). If the guest frees a buffer while the server stays alive, the presenter still holds an acquired AHB reference until the entry is evicted by 8 newer resources or the server connection is reset.

- **Delayed-close list is not a problem here.** `NoDelayCloseColorBuffer` defaults on (`virtio_gpu_gfxstream_renderer.cpp:92-93`), and `closeColorBufferLocked` forces immediate erase when that flag is enabled (`frame_buffer.cpp:2298-2339`). The delayed-close list is effectively unused.

## 3. Findings ranked by expected MB saved

### Finding 1 — Full-size `mLinear` copy for every attached-backing resource (largest, proven)

**Files/lines:**  
`deps/rutabaga-patches/rutabaga_gfx/07-gralloc-service.patch:294-307` (unconditional `attach_backing`); upstream `kumquat/server/src/kumquat_gpu/mod.rs:263-295` (same for GPU-socket `ResourceCreate3d`); `/private/tmp/gfxstream_src/host/virtio_gpu_resource.cpp:309-325` (`mLinear.resize(linearSize, 0)`); `:582-638` (all transfers read/write whole `mLinear`); `:640-708` (`TransferWithIov` uses it).

**Status:** Proven from code.

**Reasoning:** Every `ResourceCreate3d` that gets an iov backing allocates a second full-size byte vector in the `vine_kumquat` process, independent of the ColorBuffer/VkImage memory and independent of whether the guest ever CPU-locks the buffer. `resize(linearSize, 0)` zero-fills it immediately, which forces every page resident/swap-backed. With typical full-screen and app buffers this is a 1:1 duplicate of all backed buffers; this is the most likely bulk of the 464 MB swapped figure.

**Smallest safe change:** In kumquat, **do not call `attach_backing()` at allocation time**; record the `MemoryMapping`/size on `KumquatGpuResource` and attach the backing lazily on the first `GRALLOC_TRANSFER` (and on GPU-socket `TransferToHost3d`/`TransferFromHost3d`). Alternatively, in gfxstream make `VirtioGpuResource::mLinear` lazy in `AttachIov`/`TransferWithIov` and allocate/touch it only when a transfer needs it. The lazy-backing change is small and leaves the guest fd and normal CPU-lock path unchanged.

**Measurement:** `grep -E 'Rss|Pss|Swap' /proc/<vine_kumquat>/smaps_rollup` before/after boot; instrument `VirtioGpuResource::AttachIov` to sum `linearSize` over resources that never receive a TRANSFER. After the change, the server’s PSS+Swap should drop by approximately the sum of attached sizes for never-transferred resources, with CPU-lock read/write tests still passing.

### Finding 2 — GPU-socket/process resources leak on connection close or guest crash; VkDecoder objects leak too (proven mechanism, magnitude suspected)

**Files/lines:**  
Upstream `kumquat/server/src/kumquat_gpu/mod.rs:70-72,101-106,220-248,263-295,318-359,419-476`; `deps/rutabaga-patches/rutabaga_gfx/02-keep-server-alive-on-client-error.patch:73-93`; `/private/tmp/gfxstream_src/host/virtio_gpu_resource.cpp:154-156`; `frame_buffer.cpp:2504-2520`; `virtio_gpu_context.cpp:46-48`; `virtio_gpu_frontend.cpp:138-139,912-945`; `vk_decoder_global_state.cpp:6408-6416,10353-10378,10496-10499`.

**Status:** Proven leak mechanism; exact MB saved suspected because it depends on how often guest processes/connections die or drop connections without sending `CtxDetachResource`.

**Reasoning:** `KumquatGpuConnection` has no Drop cleanup and `KumquatGpu.resources` is global. Resources created over the GPU socket are removed only by explicit `CtxDetachResource`; `CtxDestroy` does not unref resources. gfxstream’s `setGuestManagedColorBufferLifetime(true)` also causes process cleanup to skip ColorBuffers. On guest process exit/crash, the connection is dropped by patch 02, but none of the following are released: `KumquatGpu.resources`, ColorBuffers, `mLinear`, gralloc-like shm mappings, gfxstream `VirtioGpuFrontend::mResources`/contexts, or Vk objects in `VkDecoderGlobalState`. During boot, app/zygote/system_server restarts can accumulate these until the server is restarted. Separately, `GpuPresenter` retains up to 8 stale AHB refs until eviction/disconnect (`gpu_presenter.cpp:26,250-255,284-293`), which keeps server-created buffers alive after the guest frees them.

**Smallest safe change:** Give `KumquatGpuConnection` a per-connection set of created context IDs and resource IDs (or a connection ID on `KumquatGpuResource`). On connection EOF/error/drop, call `rutabaga.destroy_context(ctx_id)` for its contexts and for each resource, detach backing if attached, `unref_resource`, and remove from `KumquatGpu.resources` (ref-count/keep resources still attached to another live context). For the Vk decoder path, add per-connection/per-VkDevice cleanup on the same teardown path, or have the guest driver send explicit teardown commands on normal exit. Also release stale GpuPresenter entries on `present()`/`on_complete` rather than only on eviction/disconnect.

**Measurement:** Start/kill a guest Vulkan/gralloc workload (or force a guest process restart) and compare `vine_kumquat` PSS/Swap and fd count. Add temporary logs for `KumquatGpu.resources.len()`, gfxstream `VirtioGpuFrontend::mResources.size()`, `FrameBuffer::m_colorbuffers`, and `VkDecoderGlobalState::mMemoryInfo.size()`. After the change, these counts and `/proc/<pid>/smaps_rollup` should return to baseline when the guest process/connection dies.

### Finding 3 — CPU-only buffers are still sent to the GPU server and get a host ColorBuffer/VkBuffer + `mLinear` + shm (proven)

**Files/lines:**  
`app/src/main/cpp/rootless/gralloc_gpu.c:338-339,344-382,449-465`; especially `:339` only checks `is_yuv && cpu_camera_only`; `:452-456` says CPU-only `FMT_BLOB` buffers are “plain shared memory” and `transfer()` returns 0, yet `:360-382` still sends the allocation to the server; `07-gralloc-service.patch:294-315` always creates shm + mapping + `attach_backing`.

**Status:** Proven from code.

**Reasoning:** The shm-only fast path is limited to YUV CPU/camera-only buffers. `FMT_BLOB` (Codec2 linear buffers) and ordinary RGBA CPU-only buffers still go through the gralloc `ALLOC` request. That creates a host gfxstream ColorBuffer/Buffer of full size, the full `mLinear` staging copy, and the shared-memory shadow. For `FMT_BLOB` with no `USAGE_GPU_ANY`, `transfer()` explicitly does no copy, confirming the host allocation is useless.

**Smallest safe change:** In `vine_gpu_alloc()`, decide the path from `USAGE_GPU_ANY` rather than only `is_yuv && cpu_camera_only`. If `(usage & USAGE_GPU_ANY) == 0` (and for all formats where no GPU consumer exists), allocate only a guest-shm fd with the right stride/layout and set `hostHandle = 0`, mirroring the existing YUV CPU/camera branch. Keep the host request for any buffer with GPU/composer/fb usage bits.

**Measurement:** Allocate a CPU-only `FMT_BLOB` buffer (and a CPU-only RGBA buffer) and check `vine_kumquat`'s `smaps_rollup` and resource count: current code grows them by roughly `size` (VkBuffer/ColorBuffer) + `size` (`mLinear`); after the change, no server resources and no server memory growth should occur while guest lock/unlock still works.

### Finding 4 — Fixed 128 MB gfxstream staging buffer (proven allocation; residency suspected)

**Files/lines:**  
`/private/tmp/gfxstream_src/host/vulkan/vk_common_operations.h:646-668`; `vk_common_operations.cpp:1626-1631`; used for every `readColorBuffer`/`updateColorBuffer` transfer in `vk_common_operations.cpp:3303,3764,4002`.

**Status:** Allocation is proven; how much of the 128 MB is resident/swapped is suspected (it is host-visible/mapped at init, but pages may fault only as transfers use the beginning of it).

**Reasoning:** `VkEmulation` allocates and maps a single 128 MiB host-visible staging VkBuffer at GPU init, independent of guest resolution. The transfer code only needs enough staging for the largest single ColorBuffer transfer (a 568×1280 RGBA frame is ~2.9 MB). On a UMA/Android driver this reservation can occupy or reserve a large unmovable block; at minimum it is wasted VA/heap capacity.

**Smallest safe change:** Make the staging buffer lazily sized: start with a small size (or 0) and grow/recreate to the required `bufferCopySize` on demand up to a cap, rather than always allocating `kDefaultStagingBufferSize`. Keep the existing size check in read/update paths so oversized transfers grow the buffer first.

**Measurement:** Check `/proc/<vine_kumquat>/smaps` for the mapped staging region and use `mincore()`/`smaps_rollup` before and after boot; after resizing, verify total PSS+Swap drops by the resident portion (up to ~125 MB) and screenshot/readback transfers of a full frame still pass.

### Finding 5 — `gralloc_gpu.c` keeps a shared-memory shadow for every GPU buffer, even when CPU never touches it (proven allocation; committed pages suspected)

**Files/lines:**  
`app/src/main/cpp/rootless/gralloc_gpu.c:380-382` (every non-YUV/non-CPU-YUV allocation goes through `request()` with fd return); `:403-404` stores `bufferFd` and `refcountFd`; `:467-479` mmaps the shm only on first lock; `07-gralloc-service.patch:294-304,307` creates and maps `SharedMemory` and attaches backing immediately; `:318-325` frees on last lifetime-fd close.

**Status:** Proven from code that the shm is always created and attached; the number of committed pages is suspected and often small because `ftruncate` pages are lazy and the guest only mmaps in `vine_gpu_lock()` (`gralloc_gpu.c:470-473`).

**Reasoning:** For GPU-only buffers (`USAGE_GPU_ANY`, no software read/write usage), the guest never needs a CPU-visible byte copy and may never lock the buffer. Nevertheless the server creates the memfd, maps it, and registers it as the iovec backing; that is the trigger for the expensive `mLinear` copy in Finding 1. If CPU locks do happen, the memfd pages are shared between guest and server and add another full-size allocation, but for pure GPU buffers the shm pages are mostly virtual. The actual safe saving comes from not attaching/creating the backing for buffers that never transfer.

**Smallest safe change:** Same lazy-attach change as Finding 1 plus, for gralloc, pass a “CPU backing needed” bit from `gralloc_gpu.c` (set when `usage & (USAGE_SW_READ_MASK | USAGE_SW_WRITE_MASK | USAGE_CAMERA_OUTPUT | USAGE_CAMERA_INPUT)`) and have kumquat skip `SharedMemory::new`/`MemoryMapping`/`attach_backing` for buffers without that bit. If a later CPU lock is possible without declared usage, defer creating/attaching the backing until the first `GRALLOC_TRANSFER`; the guest fd exists but the server keeps no `mLinear`/mapping cost for untouched buffers.

**Measurement:** Count `memfd:gralloc`/`memfd:rutabaga_server` mappings in `/proc/<vine_kumquat>/smaps` and sum their Pss/Swap, and log the sum of sizes of resources that receive zero `GRALLOC_TRANSFER` requests. After the change, that sum should be zero for GPU-only buffers; verify a GPU-rendered buffer still displays correctly.

### Finding 6 — `Failed to create ColorBuffer` aborts the whole server; can be returned as an error (proven)

**Files/lines:**  
`/private/tmp/gfxstream_src/host/frame_buffer.cpp:2153-2162`:
```cpp
if (cb.get() == nullptr) {
    GFXSTREAM_FATAL("Failed to create ColorBuffer:%d format:%d with:%d height:%d", ...);
}
```
Call path: `virtio_gpu_resource.cpp:146-156` → `createColorBufferWithResourceHandle` → `frame_buffer.cpp:2119-2135` → `createColorBufferWithResourceHandleLocked` → `GFXSTREAM_FATAL`. Related abort sites: handle collision `frame_buffer.cpp:2129-2130`, and `vk_common_operations.cpp:2830-2835` logs unsupported format but then dereferences an empty `std::optional` (`*internalFormatOpt`), which is UB/crash; allocation/image-view failures return `false` from `createVkColorBufferLocked` (`:2956-2961`, image creation/binding paths) and end at the same fatal. Repo evidence for the YV12 case: `07-gralloc-service.patch:278-293` says “otherwise FrameBuffer hits GFXSTREAM_FATAL and aborts vine_kumquat.”

**Status:** Proven from code.

**Reasoning:** Any failed gfxstream ColorBuffer create — unsupported/changed format, driver size limit, VkImage/VkDeviceMemory allocation failure under memory pressure, or handle collision — calls `GFXSTREAM_FATAL` and kills the entire `vine_kumquat` server, losing all guest GPU/gralloc buffers. The gralloc protocol already has an error reply path (`07-gralloc-service.patch:121-124` replies `status = -12` on `gralloc_alloc` `Err`), and the GPU-socket path already absorbs per-connection errors (`02-keep-server-alive-on-client-error.patch:73-83`), so the fatal is unnecessary.

**Smallest safe change:** In gfxstream, replace `GFXSTREAM_FATAL` at `frame_buffer.cpp:2160` with `GFXSTREAM_ERROR` and return a failure signal from `createColorBufferWithResourceHandleLocked`/`createColorBufferWithResourceHandle` (or, minimally, return without inserting into `m_colorbuffers`). In `VirtioGpuResource::Create`, check the return value of `openColorBuffer(args->handle)` at `virtio_gpu_resource.cpp:156`; today it is ignored. If it is `-1`, return `std::nullopt`. That propagates to `stream_renderer_resource_create` → `-EINVAL`, rutabaga `resource_create_3d()` error, and kumquat’s existing error reply path. Also fix `vk_common_operations.cpp:2830-2835` to `return false` when `internalFormatOpt` is empty, and replace the handle-collision fatal at `frame_buffer.cpp:2130` with an error return.

**Measurement:** Trigger a creation failure (unsupported format, oversized dimensions, or an injected `vkAllocateMemory` failure) and check: before the change `vine_kumquat` dies with SIGABRT (`pidof` disappears); after the change the server PID stays alive, `gralloc`/GPU client gets an error, and subsequent allocations still work. This is 0 MB direct saving but prevents OOM from taking down the server and all its memory state.

---

## Bottom line

The most likely explanation for the ~570 MB is **not one large static leak but a full-size per-resource copy stack**: every backed resource in `vine_kumquat` has its ColorBuffer/Vk memory plus the zero-filled gfxstream `VirtioGpuResource::mLinear` staging copy, plus the kumquat shm mapping; CPU-only buffers are also needlessly sent to the host, and GPU-socket resources are never cleaned when their connection dies because `KumquatGpuConnection` has no cleanup and gfxstream’s guest-managed lifetime disables process cleanup. The fixed 128 MB gfxstream staging buffer is an additional constant overhead.

**Highest-confidence, lowest-risk first change:** defer `attach_backing()`/`mLinear` allocation in kumquat until the first transfer (Finding 1, and enables Finding 5). In parallel, add per-connection resource/context cleanup on GPU connection drop (Finding 2), and convert the gfxstream `GFXSTREAM_FATAL` to an error return (Finding 6). No files were modified.