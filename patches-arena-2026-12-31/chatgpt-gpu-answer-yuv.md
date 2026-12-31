# ChatGPT answer — 2026-12-31T18:16:17.287Z
# https://chatgpt.com/c/6b369ad2-c948-83ed-862a-8a3eb68cb970
# title: YUV Scanout Plan
# model selector: Instant
# assistant parts: 1

Xiaomi 17 (SM8850): hardware YUV overlay scanout implementation plan
1. Architectural recommendation

The correct long-term solution is to extend the existing dd direct implementation into a multi-plane DPU hardware compositor, rather than further optimizing CPU-side YUV composition.

The SM8850 display subsystem is designed for precisely this workload: displaying independently allocated video buffers alongside GPU-rendered application interfaces, performing scaling, YUV-to-RGB conversion and blending in dedicated display hardware.

For your port, I would target three presentation paths:

Presentation path

	

Implementation

	

Priority




dd direct

	

Existing single BGRA surface scanout

	

Preserve




dd overlay

	

BGRA + NV12 hardware composition using DPU SSPPs

	

Primary target




dd gpucompose

	

GPU composition into one scanout-compatible BGRA surface

	

General fallback




fb_yuv

	

Existing CPU conversion and composition

	

Emergency fallback

The important distinction is that hardware overlay composition does not require the Adreno 840v2 to convert the video into RGB at all. The DPU can perform this operation during scanout.

Target architecture. Both IOSurfaces remain independently allocated and are fetched directly by the display controller.
Why this matters for your particular workload

The problematic video destination rectangle is 1204 × 1887, or approximately 2.27 million pixels. Your full-screen BGRA surface is another 3.16 million pixels.

Current kernel CPU consumption
281.8%
Equivalent to 2.82 CPU cores
Composition helper consumption
206.1%
61,835 CPU-ms per 30 seconds
Existing BGRA direct scanout
72–93 fps
Observed working baseline
Full-screen BGRA buffer
12.65 MB
Before stride padding

The previous analysis identifies scalar YUV conversion, scaling, BGRA blending and framebuffer copying as the expensive operations. 
arena_yuv_full(4).txt

At 90 fps, a single additional full-screen BGRA copy represents approximately 2.28 GB/s of combined memory reads and writes. That excludes the conversion itself, the original GPU rendering and the display controller's memory reads.

Consequently, increasing CPU frequencies or improving GPU interrupt latency alone cannot eliminate this particular bottleneck.

2. SM8850 DPU hardware: what needs to change
2.1 SSPP, VIG, DMA, DSPP and layer mixers

The terminology matters here because a logical display layer is not necessarily a physical hardware pipe.

Hardware block

	

Responsibility




SSPP

	

Source surface fetching, format interpretation




VIG

	

Video-capable SSPP, scaling and color-space conversion




DMA

	

Generally simpler source pipe, useful for RGB layers




QSEED

	

Hardware scaling and chroma reconstruction




CSC

	

YUV-to-RGB color-space conversion




LM

	

Layer mixer, z-order and alpha blending




DSPP

	

Post-processing of the composed display output




CTL

	

Pipeline configuration and coordinated register flush




VBIF

	

Memory traffic, QoS and bandwidth management




INTF

	

Display timing and output interface

You want a VIG pipe for the video, not a cursor plane and not the DSPP.

UBWC is a memory compression/layout mechanism, not a type of display plane. A VIG pipe can potentially support both linear NV12 and UBWC-compressed NV12, but those require different buffer layouts and register configurations.

The Linux MSM DPU driver explicitly recognizes linear and Qualcomm-compressed layouts, including NV12 and P010. 
GitHub
+1

2.2 Do not assume one additional VIG is sufficient

The earlier analysis proposes retaining VIG0/VIG1 for BGRA and assigning VIG2 to the video. 
arena_yuv_full(4).txt

That is a reasonable starting hypothesis, but it needs one important verification: why does the existing BGRA scanout use two VIG pipes?

There are several possibilities:

The panel is configured with two layer mixers.

UEFI established a split display topology.

Two pipes are used to satisfy source width or throughput constraints.

Both pipes are required by the existing scaling configuration.

If the display is split across two mixers, the video may also need to be split across VIG2 and VIG3.

Possible dual-mixer implementation. This topology must be verified against the actual CTL and LM configuration before assigning pipes.

If the existing pipeline uses one mixer, prefer one additional VIG. If it uses two, preserve the topology and allocate a compatible video pipe to each mixer.

Do not reconfigure the DSI link, DSC configuration or panel timing merely to introduce an overlay.

3. Exact SSPP programming for a linear 420v IOSurface

The most useful reference implementation is the Linux MSM DRM driver, particularly:

dpu_hw_sspp.c — source registers, format, addressing, scaler and CSC.

dpu_plane.c — plane validation, scaling calculations and bandwidth requirements.

dpu_hw_ctl.c — flush masks and mixer stage routing.

dpu_hw_lm.c — layer mixer blending.

dpu_hw_util.c — scaler and CSC programming helpers.

The first two were accessible for inspection. The raw files from your repository and yechenan's pudding_dpu.c were not accessible in this session. Therefore, the following is a register-level implementation design, with your existing function names taken from the attached earlier source analysis, rather than a verified, compilable patch against commit 99a6f01.

3.1 NV12 memory layout

Apple's 420v corresponds to 8-bit, bi-planar, video-range YCbCr 4:2:0.

For your 720 × 1280 surface:

Conceptual memory layout. Actual pitches and plane offsets must come from IOSurface metadata.

The tightly packed allocation would be:

Property

	

Value




Y plane minimum pitch

	

720 bytes




UV plane minimum pitch

	

720 bytes




Y plane size

	

921,600 bytes




UV plane size

	

460,800 bytes




Total

	

1,382,400 bytes

However, the actual pitches might be 768, 1024 or another aligned value. Never calculate the chroma address merely as base + width * height.

Retrieve the equivalent of these IOSurface properties:

C++
plane0Offset
plane0BytesPerRow
plane0Width
plane0Height

plane1Offset
plane1BytesPerRow
plane1Width
plane1Height

The 1 B/px printed in your log is not the complete allocation size per pixel. NV12 averages 1.5 bytes per luma pixel before alignment.

3.2 Source pipe register offsets

The inspected upstream MSM source defines the following SSPP-relative offsets. These are a useful register reference, but they must be matched against the SM8850 DPU catalog before being used as device-specific MMIO definitions. 
GitHub

Register

	

Offset

	

Purpose




SSPP_SRC_SIZE

	

0x00

	

Source rectangle dimensions




SSPP_SRC_XY

	

0x08

	

Source crop origin




SSPP_OUT_SIZE

	

0x0C

	

Destination dimensions




SSPP_OUT_XY

	

0x10

	

Destination origin




SSPP_SRC0_ADDR

	

0x14

	

Luma IOVA




SSPP_SRC1_ADDR

	

0x18

	

Chroma IOVA




SSPP_SRC2_ADDR

	

0x1C

	

Additional plane




SSPP_SRC3_ADDR

	

0x20

	

Additional plane




SSPP_SRC_YSTRIDE0

	

0x24

	

Packed plane 0/1 pitches




SSPP_SRC_YSTRIDE1

	

0x28

	

Packed plane 2/3 pitches




SSPP_SRC_FORMAT

	

0x30

	

Format configuration




SSPP_SRC_UNPACK_PATTERN

	

0x34

	

Component unpacking




SSPP_SRC_OP_MODE

	

0x38

	

Fetch operation




SSPP_UBWC_STATIC_CTRL

	

0x44

	

Compression configuration




SSPP_MULTIRECT_OPMODE

	

0x170

	

Shared-pipe rectangle mode

These offsets are relative to the source-pipe register block, not necessarily the start of the entire VIG block.

For a first linear-NV12 experiment, configure a dedicated VIG in single-rectangle mode, with compression disabled and no rotation.

3.3 Register values for your actual video rectangle

Your log provides:

Plain text
Surface: 720x1280
Source:  0,109 720x1128
Dest:    1,186 1204x1887

Assuming the conventional width-low/height-high register packing:

Register

	

Candidate value




SRC_SIZE

	

0x046802D0




SRC_XY

	

0x006D0000




OUT_SIZE

	

0x075F04B4




OUT_XY

	

0x00BA0001




SRC0_ADDR

	

Mapped Y-plane IOVA




SRC1_ADDR

	

Mapped UV-plane IOVA




SRC_YSTRIDE0

	

(uvPitch << 16) \| yPitch

For example, with both pitches equal to 768 bytes:

C++
SRC_YSTRIDE0 = 0x03000300;

These are rectangle/address values, not a complete working configuration. The format, unpack, scaler, CSC, pixel-extension and mixer registers still need programming.

3.4 The odd source crop is a significant complication

Notice that the source crop begins at Y = 109.

That is an odd luma row in a vertically subsampled 4:2:0 image. It is not safe to treat it as an ordinary aligned NV12 crop.

The upstream DRM plane validation and scaler implementation should be your reference for chroma alignment and supported phase calculations.

There are three implementation choices:

Approach

	

Correctness

	

Effort




Reject odd source crops

	

Correct fallback behavior

	

Low




Expand crop to an even boundary and compensate with scaler phase/clipping

	

Potentially exact

	

Medium-high




Directly implement odd chroma-phase handling

	

Exact if supported and correctly programmed

	

High

I would implement aligned cropping first, but immediately follow it with odd-crop support. Your actual VK workload frequently generates odd crop origins, so rejecting them permanently would leave much of the original problem unresolved.

Do not simply round 109 down to 108 and consider the problem solved. During scrolling, that can produce visible one-pixel jumps and chroma misalignment.

3.5 Scaling calculations
QSEED phase-step calculator
21-bit fractional phase convention from upstream dpu_plane.c
Source width
Source height
Destination width
Destination height
Horizontal upscale
1.6722×
Phase step X

0x1322DE

1,254,110
Vertical upscale
1.6729×
Phase step Y

0x1320F7

1,253,623
Copy phase steps

The upstream driver uses a 21-bit fractional phase-step convention and has separate preload defaults for QSEED3 and QSEED4. 
GitHub

For NV12, the chroma components require their own subsampling-aware scaler configuration. The existing RGB scaler register values cannot simply be reused.

Specifically, you need to establish the correct:

Luma and chroma phase steps.

Initial sampling phases.

Source dimensions for each component.

Pixel-extension settings.

Filter and preload configuration.

Chroma reconstruction mode.

The earlier answer's suggestion to find a single YUV scaler operation-mode value is incomplete. Scaling and color-space conversion are separate operations, even when both occur inside the same VIG pipeline.

3.6 CSC: video-range YUV to RGB

For 420v, the expected black and white luma levels are nominally 16 and 235.

For BT.709 video-range content, a reference conversion is:

𝑅
=
1.1644
(
𝑌
−
16
)
+
1.7927
(
𝐶
𝑟
−
128
)
R=1.1644(Y−16)+1.7927(C
r
	​

−128)
𝐺
=
1.1644
(
𝑌
−
16
)
−
0.2132
(
𝐶
𝑏
−
128
)
−
0.5329
(
𝐶
𝑟
−
128
)
G=1.1644(Y−16)−0.2132(C
b
	​

−128)−0.5329(C
r
	​

−128)
𝐵
=
1.1644
(
𝑌
−
16
)
+
2.1124
(
𝐶
𝑏
−
128
)
B=1.1644(Y−16)+2.1124(C
b
	​

−128)

The DPU CSC block needs the corresponding fixed-point coefficient matrix, input biases and output clamp values.

Use the upstream CSC setup helpers rather than inventing the hardware coefficient encoding.

Importantly, 420v tells you the nominal range and memory layout, not necessarily the color matrix. BT.601 and BT.709 content can both use this pixel format.

For the initial implementation, BT.709 limited range is a reasonable explicitly logged default for HD SDR video. Subsequently propagate the actual video color metadata through MiniIOSurface.cpp or the swap descriptor.

4. Changes to MiniIOSurface.cpp

Before implementing multi-plane display, establish a reliable interface for exporting a surface's display-readable memory.

Do not make backlight.c parse arbitrary IOSurface internal structures. Keep the memory-object and plane-layout knowledge in the IOSurface implementation.

I propose adding an internal descriptor along these lines:

C++
// Proposed interface, not an existing repository type.

enum DDFormat {
    DD_BGRA8888,
    DD_NV12_LIMITED,
    DD_NV12_FULL
};

struct DDPlaneMemory {
    uint64_t offset;
    uint64_t length;

    uint32_t pitch;
    uint32_t width;
    uint32_t height;
};

struct DDSurfaceLayout {
    uint32_t surfaceID;
    uint32_t generation;

    DDFormat format;

    uint32_t width;
    uint32_t height;
    uint32_t planeCount;

    DDPlaneMemory planes[4];

    uint64_t modifier;

    bool protectedContent;
    bool linear;
};

Add internal helpers equivalent to:

C++
bool MiniIOSurfaceGetDDLayout(
    MiniIOSurface *surface,
    DDSurfaceLayout *layout
);

bool MiniIOSurfacePinForDisplay(
    MiniIOSurface *surface,
    DDMemoryMapping *mapping
);

void MiniIOSurfaceUnpinForDisplay(
    DDMemoryMapping *mapping
);

These are proposed names. The actual object types and memory-descriptor APIs must be adapted to your kernel tree.

Why pinning matters

The video surface may be allocated in noncontiguous physical pages, even though its CPU virtual address is contiguous.

The display controller cannot consume the CPU virtual address or assume that the GPU's IOVA is valid in the DPU's SMMU domain.

The correct relationship is:

Zero-copy means mapping the same physical backing pages into the display address space. It does not mean reusing the GPU virtual address.

If both NV12 planes occupy one IOSurface allocation, map the allocation once and derive the two DPU addresses from the verified plane offsets:

C++
y_iova  = allocation_iova + plane0.offset;
uv_iova = allocation_iova + plane1.offset;

If the planes use distinct backing allocations, map them independently.

Reuse the existing dd_map() machinery

According to the attached source analysis, your backlight.c already has dd_map() and a direct-display mapping cache. 
arena_yuv_full(4).txt

Extend this cache to support multiple simultaneously active surfaces. A mapping should be keyed by the backing allocation identity and generation, not merely the IOSurface ID or CPU virtual address.

Your log already demonstrates that the RGB path benefits from cached mappings:

Plain text
dd: per frame: map 0 us, registers 59 us,
the wait for the latch 4809 us

Preserve this property for video buffers. Rebuilding DPU page tables and invalidating the entire display SMMU context every frame would unnecessarily introduce another bottleneck.

5. Changes to backlight.c

The existing dd_show_frame() should become a wrapper around a more general display transaction interface.

I would keep the single-plane API for compatibility and introduce:

C
struct dd_rect {
    int32_t x, y;
    uint32_t w, h;
};

struct dd_layer {
    uint32_t format;
    uint32_t width, height;

    uint64_t iova[4];
    uint32_t pitch[4];

    struct dd_rect src;
    struct dd_rect dst;

    uint32_t zpos;
    uint16_t alpha;

    uint32_t blend_mode;
    uint32_t color_encoding;
    uint32_t color_range;
};

struct dd_commit {
    uint64_t swap_id;

    uint32_t layer_count;
    struct dd_layer layers[4];
};

int dd_atomic_check(const struct dd_commit *commit);

int dd_atomic_commit(
    const struct dd_commit *commit,
    uint64_t *commit_sequence
);

The naming is deliberately similar to DRM atomic modesetting, but you do not need to port the entire DRM subsystem.

5.1 Separate validation from register programming

dd_atomic_check() must perform all potentially failing checks before changing active hardware state.

Validate pipe availability, layer routing, supported format, scaling ratios, pitch, source bounds, destination bounds, SMMU addressability, alpha semantics, modifier compatibility and bandwidth.

A rejected configuration should leave the previously displayed frame intact.

5.2 Program the NV12 source pipe

A conceptual implementation:

C
static int
dd_program_nv12_pipe(
    struct dd_pipe *pipe,
    const struct dd_layer *layer)
{
    if (!pipe->supports_yuv ||
        !pipe->supports_scaling ||
        !pipe->supports_csc)
        return DD_UNSUPPORTED;

    // Hardware-version-specific implementations.
    dd_pipe_set_single_rect(pipe);
    dd_pipe_set_linear_nv12(pipe);

    dd_pipe_set_addresses(
        pipe,
        layer->iova[0],
        layer->iova[1]
    );

    dd_pipe_set_pitches(
        pipe,
        layer->pitch[0],
        layer->pitch[1]
    );

    dd_pipe_set_rectangles(
        pipe,
        &layer->src,
        &layer->dst
    );

    dd_pipe_setup_qseed(
        pipe,
        layer,
        DD_CHROMA_420
    );

    dd_pipe_setup_csc(
        pipe,
        layer->color_encoding,
        layer->color_range
    );

    dd_pipe_setup_qos(pipe, layer);

    return DD_OK;
}

The helpers above are the functions you would implement from the appropriate DPU hardware revision's reference driver.

In particular, avoid guessed SRC_FORMAT and SRC_UNPACK_PATTERN constants. An incorrect component layout can produce recognizable but badly colored output, making it deceptively difficult to distinguish a format bug from a CSC bug.

5.3 Layer mixer configuration and z-order

There is another potentially serious issue in the earlier answer: it assumes that the video belongs above the BGRA surface.

That may not match the actual iOS swap semantics.

The earlier analysis describes the CPU path as drawing YUV and then applying the BGRA overlay. If that is the effective order in your current implementation, the full-screen BGRA surface contains transparent regions or controls that are intended to appear over the video.

UI above video
Video above UI
Illustration of why the actual swap blend order must be preserved.

Implement stage assignment based on the existing CPU compositor's effective ordering and blend rules, not on the printed L1/L2 numbering alone.

If BGRA is premultiplied-alpha UI over video, the mixer needs the equivalent of:

𝐶
𝑜
𝑢
𝑡
=
𝐶
𝑈
𝐼
+
(
1
−
𝛼
𝑈
𝐼
)
𝐶
𝑣
𝑖
𝑑
𝑒
𝑜
C
out
	​

=C
UI
	​

+(1−α
UI
	​

)C
video
	​


If the BGRA surface is opaque everywhere, putting it above video would hide the video completely.

Your first hardware tests should explicitly distinguish these cases.

5.4 Atomic CTL flush

The display transaction should configure all participating source pipes and mixers before issuing a coordinated flush.

C
// Pseudocode: masks are obtained from the DPU catalog.

uint32_t flush = 0;

flush |= dd_sspp_flush_mask(rgb_pipe);
flush |= dd_sspp_flush_mask(yuv_pipe);
flush |= dd_lm_flush_mask(active_lm);

dd_program_stage_routing(...);

dd_mmio_write_barrier();

dd_ctl_flush(active_ctl, flush);

if (dd_requires_explicit_start(active_ctl))
    dd_ctl_start(active_ctl);

If multiple CTLs or mixers participate, use the appropriate coordinated flush mechanism for the inherited display topology.

Do not flush the RGB pipe first and the video pipe later. That can present the new UI with an old video frame, or vice versa.

Also, do not assume the numeric flush bit for VIG2 is simply 1 << 2. Obtain the pipe-specific mask from the correct CTL implementation.

5.5 Switching back to one-layer direct scanout

When the video layer disappears, the single-BGRA commit must explicitly remove the video pipe from the layer mixer and flush the relevant state.

Otherwise, you can get:

Stale video remaining on screen.

Old video surfaces continuing to be fetched.

SMMU faults after those surfaces are freed.

Unexpected bandwidth consumption even after leaving VK Clips.

The same applies when transitioning to CPU composition or the original UEFI framebuffer.

6. Changes to MiniIOMobileFramebuffer.cpp

This is where the new functionality should integrate into the existing swap and presentation lifecycle.

The attached earlier analysis identifies the following functions and locations. These line numbers refer to the revision inspected by that analysis, not independently verified current main. 
arena_yuv_full(4).txt

Existing function or variable

	

Change




show()

	

Build a hardware composition candidate




gDirect

	

Enable hardware presentation




fOnlyLayer

	

Preserve for single-layer fast path, not as a global direct-display restriction




presenter()

	

Manage asynchronous presentation and retirement




drawYUV()

	

Retain as fallback




drawYUVRows()

	

Bypass for accepted hardware overlays




drawLayer()

	

Bypass for hardware-composed BGRA layers




copyBackBuffer()

	

Do not call for hardware composition




fShown[]

	

Track retained surfaces and their displayed generations




MiniIOSurfaceDrawn

	

Integrate producer-completion tracking




dd_show_frame()

	

Preserve as a single-layer wrapper

6.1 Replace the direct-display eligibility decision

Conceptually, your current decision resembles:

C++
if (gDirect && fOnlyLayer && isCompatibleBGRA) {
    // Existing direct scanout.
}

Do not simply remove fOnlyLayer. Instead, introduce a hardware composition planner.

C++
enum DDPresentMode {
    DD_PRESENT_NONE,
    DD_PRESENT_RGB,
    DD_PRESENT_RGB_NV12
};

struct DDPresentPlan {
    DDPresentMode mode;

    dd_commit commit;

    // Retained source objects and producer dependencies.
    DDSourceRef sources[4];

    unsigned sourceCount;
};

Then introduce a helper such as:

C++
bool MiniIOMobileFramebuffer::buildDDPlan(
    DDPresentPlan *plan
);

This function should operate on the effective current layer state, after applying the swap's set and cleared masks.

That distinction is particularly important for your workload because the log explicitly contains frames where the video layer was retained from the preceding swap.

The planner must not require both BGRA and NV12 to be newly submitted in every swap.

6.2 Initial eligibility rules

For the first implementation, accept a frame only when all these conditions hold:

C++
activeLayerCount == 2

bgra.format == BGRA
bgra.planeCount == 0
bgra.bytesPerPixel == 4

video.format == '420v'
video.planeCount == 2

bgra.isDisplayMappable
video.isDisplayMappable

video.isLinear
video.isSDR

!video.isProtected
!video.hasUnsupportedRotation
!video.hasUnsupportedTransform

hardwareSupportsBlendOrder
hardwareSupportsCrop
hardwareSupportsScale
hardwareSupportsBandwidth

Initially, require the BGRA surface to satisfy the same conditions as your current working direct path.

Later, relax these constraints independently as you establish hardware capabilities.

6.3 Proposed show() control flow
C++
void MiniIOMobileFramebuffer::show(/* existing args */)
{
    // Existing swap handling.
    // Apply layer set/clear masks.
    // Resolve effective layer state.

    if (gDirect) {
        DDPresentPlan plan = {};

        if (buildDDPlan(&plan)) {
            DDResult result = submitDDPlan(&plan);

            if (result == DD_SUCCESS) {
                // Preserve existing swap bookkeeping.
                // Transfer references to in-flight state.
                // Do not execute CPU composition.
                return;
            }

            // Release only resources not owned by DPU.
            // Record the rejection or failure reason.
        }
    }

    // Existing CPU fallback.
    // drawYUV()
    // drawLayer()
    // copyBackBuffer()
}

The return above represents the successful presentation branch, not necessarily a literal early return in your current function. Preserve any mandatory swap callbacks, counters, timestamps and bookkeeping that currently occur after the direct-display branch.

6.4 Handle partial updates

Your log includes:

Plain text
fb_yuv: a video layer in 115 of these frames,
in 102 of them kept from the swap before

This is an especially favorable case for hardware composition.

When the video surface remains unchanged and only the BGRA UI is updated, the DPU should keep using the existing video mapping and configuration.

When only the video changes, update the video source addresses without unnecessarily rebuilding the RGB configuration.

Change between swaps

	

Required work




New BGRA, same video

	

Update RGB address and relevant state




Same BGRA, new video

	

Update NV12 addresses




Same surfaces, new crop

	

Update source geometry and scaler




Same surfaces, new destination

	

Update output geometry and scaler




Video removed

	

Disable video mixer stage




Identical effective state

	

Potentially skip hardware reprogramming

This optimization should make scrolling and animated UI over a stationary video particularly inexpensive.

7. GPU fences, DPU completion and IOSurface lifetime

This is arguably the most important correctness requirement in the entire implementation.

There are three distinct synchronization events:

Event

	

Meaning




Producer completion

	

GPU or decoder has finished writing the surface




Display latch

	

DPU has accepted the new display configuration




Buffer retirement

	

DPU no longer needs the previously displayed surface

Display latch and buffer retirement must not automatically be treated as the same event.

Conceptual timing. The precise retirement event depends on the DPU interface mode and hardware completion semantics.
7.1 Producer fences

Before committing a new frame, wait for the dependencies of both surfaces.

For BGRA, this means integrating the existing GPU submission/completion tracking and hakios_gpu_wait() machinery.

For NV12, the correct dependency depends on how videocodecd produces the surface:

Producer

	

Required synchronization




Software decoder

	

CPU writes complete and required cache synchronization performed




Adreno compute or render

	

GPU completion fence




Hardware video decoder

	

Decoder completion fence and memory visibility




Imported external allocation

	

Explicit or correctly tracked implicit producer fence

Do not assume that a GPU fence covers a hardware decoder's writes.

Likewise, an IOSurface drawn counter is sufficient only if its increment is guaranteed to occur after the relevant writes have completed and become visible to the DPU.

The earlier analysis mentions yechenan's pandora_gpu_wait(pandora_gpu_issued()) implementation. 
arena_yuv_full(4).txt

That is useful as an initial conservative synchronization mechanism, but waiting for the latest globally issued GPU submission can stall display presentation behind unrelated GPU work.

The better implementation is per-surface producer dependency tracking.

7.2 Add an in-flight display state

I would introduce three presentation states:

C++
struct DDFrameState {
    uint64_t swapID;
    uint64_t commitSequence;

    DDSourceRef sources[4];
    unsigned sourceCount;

    bool submitted;
    bool latched;
    bool retired;
};

DDFrameState *fDDPending;
DDFrameState *fDDActive;
DDFrameState *fDDRetiring;

The lifetime sequence is:

C++
prepareFrame(next);
retainSurfaces(next);
pinDisplayMappings(next);

waitForProducerDependencies(next);

commitToDPU(next);

waitForLatch(next);

// The new frame becomes active.
// The old frame moves to retirement tracking.

retirePreviousFrameWhenSafe();

The newly active frame must remain pinned while the DPU continues scanning it, even after its first successful presentation.

If the same surface is referenced by multiple frame states, reference-count its display mapping.

7.3 Swap completion versus release fence

Preserve the distinction between:

Notification that a swap was accepted or presented.

Permission for the producer to overwrite or recycle its buffer.

If your current Apple-facing framebuffer ABI conflates these concepts, inspect how backboardd interprets the existing completion callback before changing its timing.

A safe initial implementation can be conservative and delay buffer reuse until confirmed retirement. Optimize later once the precise latch and frame-done semantics are established.

7.4 Do not unmap on a failed flush

A timeout does not prove that the DPU rejected the new addresses.

If dd_flush_wait() times out:

Retain both old and new mappings.

Determine which hardware state actually became active.

Restore a known-good configuration.

Confirm that the DPU no longer references the failed transaction.

Only then release its mappings.

Otherwise, an intermittent latch timeout can turn into an SMMU fault or corrupted display.

8. GPU composition fallback

Hardware overlays should be the preferred route for the specific two-layer workload. Nevertheless, GPU composition is the more general solution for complex layer configurations.

I would implement it as a parallel development path, especially because odd source crops, transformations, color management and multiple video layers may complicate the DPU implementation.

8.1 Important correction to the earlier answer

Converting the NV12 video into a BGRA surface does not by itself make the frame eligible for your existing direct path.

You would still have:

Plain text
Layer 1: Full-screen BGRA UI
Layer 2: Converted BGRA video

Your direct path expects one final BGRA surface.

Therefore, the GPU fallback needs to perform both conversion and composition into a single display-compatible target.

Avoid a two-pass implementation that first creates a full RGB video intermediate and then composites it into another full-screen buffer.

8.2 Best hook point

There are two realistic userland integration points.

Hook

	

Advantages

	

Disadvantages




Render server swap assembly in backboardd

	

Existing GPU context, access to layer state

	

Requires identifying the actual private swap submission path




Dedicated display-composition service

	

Controlled implementation, easier testing

	

Requires new kernel/userland IPC and surface-sharing protocol

The first is preferable if the swap assembly can be intercepted reliably.

The second is a good engineering fallback if Apple's private render-server interfaces prove too difficult to modify.

Do not try to instantiate Vulkan inside MiniIOMobileFramebuffer.cpp. Your BoardGPU.cpp and Adreno kernel driver provide the kernel submission machinery; Vulkan and Metal translation belong in userland.

8.3 Metal2Vulkan implementation

Your repository README identifies metal2vulkan, Turnip and AdrenoMetal as components of the current GPU stack, including the host-surface plumbing. 
GitHub

Use that existing surface import mechanism to expose:

Plain text
NV12 plane 0 → R8Unorm texture
NV12 plane 1 → RG8Unorm texture
UI surface   → BGRA8Unorm texture
Output       → BGRA8Unorm render target

This avoids depending on native Vulkan multi-planar YCbCr sampler support in the first implementation.

Native VK_FORMAT_G8_B8R8_2PLANE_420_UNORM with sampler YCbCr conversion is also a possible route, but separate R8/RG8 textures are easier to debug and integrate with a Metal-style abstraction.

8.4 Example Metal fragment shader

The following is a reference implementation for SDR BT.709 limited-range video with premultiplied UI above the video.

metal
#include <metal_stdlib>
using namespace metal;

struct ComposeParams {
    float2 panelSize;
    float2 videoSize;

    float4 srcRect; // x, y, width, height
    float4 dstRect;

    float2 chromaOffset;
};

fragment float4 composeNV12(
    float4 position [[position]],

    texture2d<float> ui [[texture(0)]],
    texture2d<float> yTex [[texture(1)]],
    texture2d<float> uvTex [[texture(2)]],

    constant ComposeParams& p [[buffer(0)]]
) {
    constexpr sampler linearSampler(
        coord::normalized,
        address::clamp_to_edge,
        filter::linear
    );

    float2 xy = position.xy;

    float4 foreground = ui.sample(
        linearSampler,
        xy / p.panelSize
    );

    float2 relative =
        (xy - p.dstRect.xy) / p.dstRect.zw;

    bool inside =
        all(relative >= float2(0.0)) &&
        all(relative < float2(1.0));

    if (!inside) {
        return foreground;
    }

    float2 sourcePixel =
        p.srcRect.xy +
        relative * p.srcRect.zw;

    float2 sourceUV =
        sourcePixel / p.videoSize;

    float y = yTex.sample(
        linearSampler,
        sourceUV
    ).r;

    float2 cbcr = uvTex.sample(
        linearSampler,
        sourceUV + p.chromaOffset
    ).rg;

    y = (y * 255.0 - 16.0) / 219.0;

    cbcr = (cbcr * 255.0 - 128.0) / 224.0;

    float3 video;

    video.r = y + 1.5748 * cbcr.y;

    video.g = y
        - 0.187324 * cbcr.x
        - 0.468124 * cbcr.y;

    video.b = y + 1.8556 * cbcr.x;

    video = clamp(video, 0.0, 1.0);

    // Premultiplied UI over opaque video.
    float3 composed =
        foreground.rgb +
        video * (1.0 - foreground.a);

    return float4(composed, 1.0);
}

This is a shader prototype, not a verified shader compiled through your current metal2vulkan revision.

It assumes a common nonlinear SDR color representation for the two inputs. Proper chroma siting, color transfer functions, output alpha outside the video rectangle and color-management semantics need to match your compositor.

8.5 Avoiding a full-screen copy stall

Allocate a persistent ring of scanout-compatible BGRA IOSurfaces.

For example:

C++
ComposeTarget targets[3];

Each target must have:

Plain text
GPU renderable
DPU readable
Known linear layout
Compatible pitch
Persistent DPU mapping
Producer completion fence
Display retirement state

Render directly into the next available target.

Do not render into a private tiled image and then copy it to a linear IOSurface unless your GPU stack cannot render directly to the scanout-compatible allocation.

The ideal submission sequence is:

Plain text
Wait for UI and video producer dependencies
        ↓
GPU composition render pass
        ↓
GPU cache visibility / completion fence
        ↓
Existing dd_show_frame()
        ↓
DPU scanout
        ↓
Target retirement

Use the existing display-oriented GPU queue or ring where possible. Your boot log identifies separate GPU rings, with ring 0 designated for backboardd. That makes it a sensible candidate for latency-sensitive composition, subject to the actual submission scheduling implementation.

Do not call vkDeviceWaitIdle() per frame. Use per-submission fences or timeline synchronization.

8.6 Estimated memory bandwidth
Estimated display memory traffic
Presentation rate
90 fps
30
60
90
120

DPU hardware overlay

1.26 GB/s

GPU single-pass composition + scanout

3.54 GB/s

GPU composition + extra full-screen copy

5.82 GB/s

Approximate uncompressed full-buffer traffic. Excludes producer rendering, decoder writes, padding, cache effects, compression and display prefetch overhead.

The GPU solution is substantially better than CPU composition, but hardware overlay remains the more bandwidth-efficient and power-efficient architecture.

9. What to borrow from yechenan's pudding_dpu.c

The attached analysis describes yechenan's implementation as whole-frame zero-copy scanout using SMMU mappings, source-address updates, CTL flush and latch verification. It does not establish that the implementation already supports independent YUV overlays. 
arena_yuv_full(4).txt

That distinction is important.

Existing mechanism

	

Reuse for NV12 overlay




DPU register discovery

	

Yes




Existing display topology

	

Yes




SMMU mapping

	

Extend to multiple active surfaces




Cached IOVA slots

	

Extend




Source-address flipping

	

Yes, for both Y and UV




CTL flush

	

Extend to additional SSPPs and LM state




GPU producer wait

	

Replace or extend with per-surface dependencies




Current-address verification

	

Extend to additional pipes where supported




SMMU fault rollback

	

Extend to transactional multi-plane rollback




Existing RGB scaler setup

	

Reference only




YUV CSC

	

New implementation required




Layer mixer stage routing

	

New implementation required

The upstream code should be treated as the foundation for buffer presentation, not as a complete NV12 hardware compositor.

Reference: yechenan/ios27-xiaomi17-pudding.

10. SM8850-specific hardware discovery

Before writing to an unused VIG, add a read-only DPU diagnostic command to your kernel.

I would name it:

Plain text
dd_dump_topology()

It should report the DPU hardware revision, active CTLs, LM assignments, source pipes, mixer stage routing, source formats, scaler versions, CSC sub-block locations, current fetch addresses, clock state, flush state and relevant SMMU configuration.

A particularly valuable approach is to capture a known-good NV12 hardware overlay configuration under HyperOS and compare it with your iOS port.

If you have a rooted Android environment with the appropriate debug facilities, inspect the Qualcomm display driver's state, DRM plane assignments and hardware register dumps while playing an ordinary SDR video.

The useful reference sources are the matching vendor display driver and device-tree/catalog definitions, not only KGSL.

KGSL is relevant to GPU allocations and synchronization. It is not the primary source for DPU mixer and SSPP register programming.

Source-code discovery commands

On your local checkout:

Bash
git grep -nE \
'dd_show_frame|dd_flush_wait|dd_map|fOnlyLayer|gDirect'

git grep -nE \
'MiniIOSurfaceDrawn|drawYUVRows|drawYUV|copyBackBuffer'

git grep -nE \
'IOSurface|planeOffset|planeBytesPerRow|modifier' \
-- kernel gpu

In a matching Qualcomm display driver checkout:

Bash
rg -n \
'SSPP_SRC_FORMAT|SSPP_SRC_UNPACK_PATTERN|SSPP_SRC1_ADDR'

rg -n \
'setup_scaler|setup_csc|setup_blendstage|setup_blend_config'

rg -n \
'SM8850|sm8850|canoe|pudding'

rg -n \
'DRM_FORMAT_NV12|SDE_PIX_FMT_Y_CBCR_H2V2'

For the exact register definitions, investigate the corresponding sde_hw_sspp.c, sde_hw_ctl.c, sde_hw_lm.c and hardware catalog files in Qualcomm's downstream display driver.

Do not transplant an entire older DPU initialization sequence into the inherited SM8850 display state. Port the specific format, scaling, CSC and stage-routing operations.

11. Instrumentation and verification
11.1 New boot arguments

I suggest introducing independently controllable experimental features.

Proposed boot argument

	

Function




dd_overlay=1

	

Enable NV12 hardware overlays




dd_overlay_test=1

	

Enable synthetic overlay tests




dd_overlay_log=1

	

Enable detailed diagnostics




dd_overlay_odd=1

	

Enable experimental odd-crop support




dd_gpucompose=1

	

Enable GPU composition fallback




dd_overlay=0

	

Preserve existing behavior

Keep hardware overlay disabled by default until the retirement and rollback paths are tested.

11.2 Log accepted configurations

Example of the desired output:

Plain text
dd: overlay accepted swap=11256 layers=2

dd: RGB surface=1 pipe=VIG0
    size=1206x2622 pitch=4864

dd: NV12 surface=1096 pipe=VIG2
    size=720x1280 modifier=linear
    pitchY=768 pitchUV=768
    iovaY=0x........ iovaUV=0x........

dd: src=0,109,720,1128
    dst=1,186,1204,1887

dd: CSC=BT709 limited
    blend=premultiplied
    stage=...

dd: producer RGB=ready NV12=ready
dd: commit=11256 flush=0x........
dd: latch=ok
dd: retire previous=11255

The pipe assignments and pitches in this example are illustrative, not verified values from your device.

11.3 Log rejection reasons

Replace a generic not direct diagnosis with structured reason counters:

Plain text
dd_overlay_reject:
    unsupported_format
    unsupported_modifier
    unsupported_crop
    unsupported_rotation
    unsupported_alpha
    no_available_pipe
    no_available_stage
    bandwidth_limit
    mapping_failure
    producer_timeout
    latch_timeout

Aggregate these counters periodically rather than printing every rejected frame.

This will immediately reveal whether the remaining lag is caused by odd crops, unsupported layer arrangements or hardware resource limitations.

11.4 Timing instrumentation

Track separate timing distributions for:

Plain text
producer_wait_rgb_us
producer_wait_yuv_us
mapping_us
scaler_setup_us
register_programming_us
ctl_flush_us
latch_wait_us
retirement_wait_us
presenter_cpu_us

Record p50, p95 and maximum values.

Do not measure only the total time spent in show(). Waiting for a producer fence or display latch can consume wall-clock time without consuming significant CPU time.

11.5 Performance targets
Initial acceptance criteria
Observed baseline versus proposed engineering targets

Kernel task CPU per 30-second test

Laggy baseline

84,547 ms

Initial target

≤ 5,000 ms

Overlay presentation
60–90 fps
For continuously updated test swaps
CPU composition calls
0
For accepted overlay frames
Cached mapping
~0 µs
Steady-state target
Display SMMU faults
0 new
Relative to initial status

These are targets, not benchmark results.

Also distinguish video decoding frame rate from compositor presentation rate. A 30 fps video can be displayed correctly on a 90 Hz panel while the UI updates independently at 90 fps.

Your logs contain FSR 0x400 even during successful RGB direct scanout. Therefore, establish what that existing status represents and detect newly occurring faults rather than treating every nonzero FSR value as evidence that the new overlay failed.

12. Recommended hardware test sequence

Do not begin with VK Clips. It combines decoding, surface recycling, asynchronous swaps, scaling, odd cropping and animated UI, making individual faults difficult to isolate.

Bring-up checklist
0 / 10

Topology discovery

Read active CTL, LM, VIG and SMMU state.

Synthetic RGB overlay

Verify a second pipe, mixer stage and atomic flush.

Static NV12 color bars

Verify Y/UV addressing, unpack order and CSC.

Aligned source cropping

Verify nonzero even crop origins.

NV12 hardware scaling

Test 720×1280 to larger destination rectangles.

UI alpha composition

Verify transparent holes and foreground controls.

Odd source cropping

Test the actual Y=109 crop and chroma phase.

Buffer cycling

Verify producer fences and display retirement.

Overlay removal

Alternate between BGRA-only and NV12 swaps.

VK Clips and Safari

Run repeated 30-second and extended stress tests.
Copy test checklist

The second test — displaying an independent RGB overlay — is particularly valuable.

If it fails, you know the problem is in pipe allocation, mixer routing, clocking or CTL programming, rather than NV12 layout or CSC.

13. Pitfalls and failure signatures

Symptom

	

Likely cause




Video is green or purple

	

UV order, unpack configuration or chroma address




Grayscale video

	

UV plane not fetched or CSC disabled




Washed-out blacks

	

Limited/full-range mismatch




Incorrect colors but correct geometry

	

BT.601/BT.709 mismatch




Horizontal corruption

	

Incorrect pitch or compressed layout




Diagonal tearing

	

Incorrect stride, mapping or synchronization




One-pixel color shifts during scrolling

	

Odd-crop chroma phase




Video disappears behind UI

	

Incorrect stage order or opaque BGRA alpha




Controls disappear

	

Video incorrectly placed above UI




Flicker at split boundary

	

Dual-mixer phase or rectangle mismatch




Black screen after leaving video

	

Video stage not disabled correctly




Random corruption after several seconds

	

Premature IOSurface reuse




SMMU fault during surface recycling

	

Mapping released before retirement




Display underruns

	

Insufficient clock, bandwidth or VBIF QoS




Correct static image but broken playback

	

Producer/consumer synchronization

UBWC

Do not infer linear layout solely from the 420v FourCC.

A compressed or tiled NV12 allocation may contain metadata planes and alignment requirements that differ substantially from ordinary linear NV12.

Your first implementation should accept only explicitly verified linear allocations.

Later, implement UBWC using the SM8850-specific compression configuration and actual allocation metadata. Do not merely set the UBWC enable bit on a linear buffer.

HDR and 10-bit

Keep HDR and P010 outside the first implementation.

They require additional consideration of 10-bit CSC, transfer functions, color primaries, tone mapping and output precision.

A correctly decoded 10-bit video is not necessarily suitable for direct presentation through the existing SDR display configuration.

Display bandwidth and clocks

UEFI may have configured sufficient bandwidth for the existing RGB framebuffer but not for additional independently fetched and scaled video planes.

Monitor underrun counters and establish the appropriate display bandwidth and clock votes.

Increasing Adreno GPU frequency will not resolve DPU fetch underruns.

14. Assessment of the earlier CPU optimization proposal

I would not directly apply the NEON code from arena_yuv_full.txt.

There are several concrete problems with that sketch:

vqtbl2q_u8 addresses a 32-byte lookup table, not a complete 256-entry conversion table.

Its return type is uint8x16_t, not uint8x16x2_t.

The source pixels selected by a scaled destination rectangle are not necessarily contiguous.

Unsigned 8-bit intermediate arithmetic can wrap before saturation.

The example shift by eight on an 8-bit vector is not a valid general implementation of the proposed conversion.

The earlier answer presents this as a sketch, but it should not be mistaken for a usable NEON patch. 
arena_yuv_full(4).txt

If you need an optimized CPU emergency fallback, use signed 16-bit or 32-bit fixed-point arithmetic with saturating narrowing, vectorized chroma expansion and precomputed horizontal sampling indices.

I would also be cautious about directly composing multiple layers into live panel memory using toPanel(). That can introduce tearing or partially composed scanlines if the scan-pacing assumptions no longer hold.

Neither CPU optimization is necessary for frames that successfully take the new hardware overlay path.

15. Recommended implementation order

Phase

	

Work

	

Risk

	

Expected result




1

	

DPU topology dump and IOSurface layout diagnostics

	

Low

	

Establish hardware facts




2

	

Static second RGB plane

	

Medium

	

Verify mixer and CTL programming




3

	

Static linear NV12 plane

	

Medium

	

Verify addressing and CSC




4

	

Scaling and aligned cropping

	

Medium

	

Hardware video presentation




5

	

Atomic commit and buffer retirement

	

High correctness importance

	

Reliable playback




6

	

Integrate buildDDPlan() into show()

	

Medium

	

Automatic overlay selection




7

	

Odd crops and retained-layer updates

	

Medium-high

	

VK Clips and Safari compatibility




8

	

GPU composition fallback

	

Medium-high

	

General unsupported-layer acceleration




9

	

UBWC, HDR, rotation and additional planes

	

High

	

Broader hardware compatibility

Final recommendation

For your specific Xiaomi 17 port, I would prioritize a minimal DRM-style atomic hardware composition layer inside the existing backlight.c direct-display implementation, supported by IOSurface plane-layout export and a hardware composition planner in MiniIOMobileFramebuffer.cpp.

The intended steady-state path is:

Plain text
show()
  └── buildDDPlan()
        ├── Single BGRA
        │     └── Existing dd_show_frame()
        │
        ├── BGRA + compatible NV12
        │     └── dd_atomic_commit()
        │           ├── RGB SSPP
        │           ├── NV12 VIG + QSEED + CSC
        │           ├── Layer mixer
        │           └── Atomic CTL flush
        │
        ├── Other GPU-composable layers
        │     └── Userland GPU composition
        │           └── Existing dd_show_frame()
        │
        └── Unsupported configuration
              └── Existing CPU compositor

This would eliminate the expensive drawYUV(), drawYUVRows(), full-screen CPU blending and copyBackBuffer() operations for supported video frames without changing how applications submit their IOSurfaces.

Remaining verification blockers: I could inspect your uploaded logs, the earlier analysis, your repository's public README and the upstream MSM SSPP/plane implementations. I could not retrieve your current raw kernel source files, yechenan's actual pudding_dpu.c, or a matching SM8850 vendor DPU register catalog in this session. Consequently, the exact VIG base addresses, QSEED revision, CSC register encodings, CTL flush masks and active mixer topology remain unverified. The proposed code is an implementation specification, not a tested patch.

I would resolve those hardware-specific unknowns before committing any new MMIO writes. The architectural direction, however, is clear: your existing working BGRA zero-copy path provides a substantial part of the infrastructure needed to implement true hardware video overlays.
