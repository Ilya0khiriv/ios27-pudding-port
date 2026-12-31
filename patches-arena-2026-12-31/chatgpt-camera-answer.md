# ChatGPT answer — 2026-12-31T18:12:57.132Z
# https://chatgpt.com/c/6b369a4d-2620-83ed-ac42-e9ebc887f22b
# model: Proposed argument:

Camera porting roadmap — Xiaomi 17 (pudding), iOS 27.3
1. Initial findings: ios-hyper is a very relevant reference

The promising finding is that melvincarroz/ios-hyper already claims working physical camera support on the Xiaomi 17 Pro Max, including all three rear cameras and the front-facing camera, using a custom ISP implementation.

This makes it a substantially more relevant reference than a generic Linux Qualcomm camera driver or an older Android-to-iOS port.

However, there is an important distinction: its README explicitly states that cameras are currently disabled on the Xiaomi 17 Pro (Pandora). Camera support has been demonstrated on Popsicle, not across the entire Xiaomi 17 family. 
GitHub

Property

	

ios-hyper

	

Our port




Repository

	

ios-hyper

	

ios27-pudding-port




Primary device

	

Xiaomi 17 Pro Max

	

Xiaomi 17




Codename

	

Popsicle

	

Pudding




SoC

	

Snapdragon 8 Elite Gen 5

	

Snapdragon 8 Elite Gen 5




Platform

	

SM8850

	

SM8850




iOS version

	

27.0 reference build

	

27.3




Kernel architecture

	

XNU with Qualcomm hardware support

	

XNU with Qualcomm hardware support




GPU

	

Adreno 840 / Turnip

	

Adreno 840 / Turnip




Physical camera

	

Reported working

	

Target for implementation

The shared SoC is particularly important because much of the camera controller infrastructure should be reusable. Sensor configuration, power sequencing, CSI routing, calibration and private iOS framework compatibility are separate problems.

The recommended approach is to transplant the existing Qualcomm camera backend and adapt its board-specific configuration, rather than implement Apple's proprietary ISP architecture from scratch.

2. Camera development already undertaken in ios-hyper

The ios-hyper changelog reveals several important implementation details beyond basic camera support.

Date

	

Camera development

	

Relevance to Pudding




December 26

	

Cached mapping of camera preview buffers reduced copying time from 11 ms to 1 ms

	

High




December 26

	

Camera service handling of image callbacks corrected

	

High




December 26

	

Video recording switched from HEVC to H.264

	

High




December 26

	

Camera startup latency reduced

	

High




December 26

	

Photo and preview cropping aligned

	

Medium




December 27

	

OpenGL support extended to camera pixel formats

	

High




December 27

	

Rear-display camera preview and controls

	

Not required




December 28

	

GPU-based camera and video presentation

	

Critical




December 28

	

Preview rotation and resizing optimized

	

High




December 29

	

Pandora support introduced with cameras disabled

	

Critical compatibility warning

These changes are documented in the reference repository. 
GitHub

Particularly relevant to our current GPU problem

The December 28 changelog describes camera and video presentation previously consuming almost three CPU cores, before the introduction of GPU-based presentation.

The old implementation can be selected using:

Plain text
fb_yuvlayer=1

That is directly relevant to the 420v video-layer performance problem currently being investigated in our port.

A functional camera will continuously produce precisely the sort of bi-planar YUV surfaces that are causing problems with VK Clips and other video content. Consequently, fixing YUV presentation before beginning camera integration is the correct dependency order.

A 1080p NV12 stream at 30 FPS produces approximately 93 MB/s of image data. Multiple intermediate copies, conversion to BGRA and synchronous GPU waits can substantially increase the processing cost.

3. Reference repository architecture and source locations

There is a complication with importing code from the current ios-hyper tree: the project has undergone significant restructuring since the hyper-90a5447 revision on which our kernel work is based.

The reference project now separates its XNU additions, hardware drivers, device descriptions and Darwin userland components.

Verified repository paths

Path

	

Purpose




drivers/board/

	

Qualcomm hardware drivers




kernel/UPSTREAM

	

Pinned upstream XNU revision




kernel/overlay/

	

Additional XNU source files




kernel/patches/

	

Modifications to Apple's XNU sources




kernel/patches/series

	

Kernel patch ordering




kernel/assemble.sh

	

Constructs the compilable XNU tree




kernel/import-patch.sh

	

Imports patches from older repository layouts




kernel/build.sh

	

Kernel compilation




kernel/syntax-check.sh

	

Driver syntax and type checking




darwin/userland/

	

Darwin userland components




userland/userland/src/board/

	

Userland copies of kernel device interfaces




bsd/dev/board/drivers.c

	

Centralized board-driver startup in assembled XNU




workbench/run.sh

	

Host-side driver testing




tools/boards.py

	

Board configuration validation




tools/device.py

	

Device package management




devices branch

	

Device-specific packages and SoC descriptions

The changelog identifies the assembled XNU tree as xnu-12377-hakios. It also confirms that camera drivers are included in the hardware-model test suite. 
GitHub
+1

Shared hardware infrastructure worth importing

The following headers are documented in the reference repository:

Header

	

Function

	

Camera relevance




board/mmio.h

	

Register access

	

Essential




board/time.h

	

Timing and hardware waits

	

Essential




board/cache.h

	

Cache maintenance and barriers

	

Essential




board/smmu.h

	

SMMU register definitions

	

Essential




board/rpmh.h

	

RPMh power requests

	

Essential




board/cmd_db.h

	

RPMh resource lookup

	

Essential




board/spmi.h

	

PMIC communication

	

Essential




board/tlmm.h

	

GPIO and pin configuration

	

Essential




board/scm.h

	

Secure monitor calls

	

Potentially required




board/i2c_gpio.h

	

GPIO-based I2C

	

Potentially useful




board/kernel.h

	

Common kernel declarations

	

Integration dependency




board/log.h

	

Driver logging

	

Debugging

Do not replace our existing versions of these headers indiscriminately. Changes to shared RPMh, SMMU or cache infrastructure could regress the GPU, modem, audio or display drivers.

Source inspection limitation

I could retrieve the repository README and extensive changelog, but GitHub's directory listings and recursive tree API were inaccessible through the available retrieval mechanism. I also could not unpack our sources/kernel-src.tar.gz remotely.

Therefore, I cannot responsibly give an exhaustive list of camera-specific filenames, exact function signatures, sensor register tables or individual camera commit hashes. The paths above are verified; proposed filenames in the implementation plan below are explicitly identified as proposals.

This is important because the reference repository genuinely has a working camera implementation, and we should inspect and reuse that implementation rather than accidentally design a second, incompatible one.

4. Full camera stack required for iOS 27.3

The camera port can be divided into three relatively independent systems:

Physical sensor acquisition.

Image processing and buffer transport.

Integration with Apple's capture services.

Proposed Pudding camera architecture
Conceptual architecture. The exact division of ISP processing between kernel, CPU and GPU must be confirmed from ios-hyper's source.
4.1 Kernel-level hardware support

Subsystem

	

Responsibility

	

Portability from Popsicle




CAMCC

	

Camera clocks, PLLs, clock gates

	

High




RPMh / regulators

	

Camera power rails and resource votes

	

Medium




CCI / I2C

	

Sensor register communication

	

High




TLMM

	

Reset, enable and control pins

	

Board-specific




MCLK

	

Sensor master clock

	

Medium




CSIPHY

	

MIPI electrical interface

	

High




CSID

	

CSI-2 packet decoding

	

High




VFE / IFE

	

Image acquisition and DMA

	

High




CPAS / CAMNOC

	

Camera interconnect and bandwidth

	

High




SMMU

	

DMA address translation

	

High, configuration dependent




Sensor initialization

	

Register tables and operating modes

	

Sensor-specific




EEPROM / OTP

	

Module calibration

	

Sensor-specific




VCM / OIS

	

Autofocus and stabilization

	

Module-specific




Interrupt handling

	

Frame start/end and DMA completion

	

High

High portability does not mean identical configuration. Even on the same SM8850 platform, the board may assign different camera interfaces, clock outputs, stream IDs and GPIOs.

4.2 Sensor control

The sensor driver needs to implement:

Power-on and power-off sequences.

Sensor chip-ID verification.

Mode-specific register initialization.

Frame timing and MIPI configuration.

Exposure time and analog/digital gain.

Stream start and stop.

Optional autofocus and stabilization.

The first objective is not autofocus, HDR or high-resolution photography. It is receiving a valid RAW frame from one physical sensor.

4.3 Image signal processing

A Bayer RAW image is not directly suitable for the standard iOS camera preview.

The ISP pipeline typically needs:

RAW Bayer acquisition

RAW10 or RAW12 sensor output
Black-level correction and debayering
White balance, colour matrix, exposure
Tone mapping and RGB-to-YUV conversion
NV12 / 420v IOSurface

The reference repository describes its ISP as custom. We should establish whether it uses Qualcomm hardware for image processing, GPU compute shaders, CPU processing, or a hybrid approach.

That distinction determines whether additional Qualcomm ISP firmware and processing engines are actually required.

Do not assume we need to port the entire Android CamX/CHI stack. That would introduce substantial dependencies on Android-specific libraries, kernel interfaces and proprietary components.

4.4 Darwin userland integration

Component

	

Role




Camera.app

	

Native camera interface




AVFoundation

	

Capture device discovery and session management




CoreMedia

	

Sample buffers, timing and format descriptions




CoreVideo

	

Pixel buffers




IOSurface

	

Shared image storage




cameracaptured

	

Capture service integration




libhakios-capture.dylib

	

Custom capture backend integration




libhakios-camapp.dylib

	

Camera.app compatibility adjustments




VideoToolbox

	

Video encoding




PhotoKit / Photos services

	

Saving captured media




TCC

	

Camera access authorization

The existing dylib names are from our port context. Their exact implementations and current functionality remain unverified.

The intended flow should be approximately:

Plain text
Physical sensor
    ↓
Qualcomm camera driver
    ↓
RAW frame buffer
    ↓
Custom ISP
    ↓
CVPixelBuffer backed by IOSurface
    ↓
CMSampleBuffer
    ↓
Capture service
    ↓
AVFoundation
    ↓
Camera.app

For the first implementation, we should retain as much of Apple's upper-level capture architecture as possible.

Replacing the entire AVFoundation capture interface would make third-party camera compatibility significantly harder.

4.5 Privacy and entitlements

The camera backend must operate within the existing iOS permission model.

We need to inspect:

The entitlements of cameracaptured.

Sandbox access to the custom camera device interface.

Mach service registration and lookup.

Injection configuration for the capture dylib.

TCC authorization for requesting applications.

Camera-use indicator behavior.

Lock-screen camera operation.

A narrowly scoped entitlement or sandbox compatibility adjustment is preferable to globally disabling camera privacy checks.

5. Identifying the Xiaomi 17 camera hardware

This is the most important board-specific task.

We cannot assume that Pudding uses the same camera sensors as Popsicle, even though the phones belong to the same generation.

For every physical camera, collect:

Parameter

	

Required information




Sensor model

	

Exact chip and module variant




Sensor ID

	

Chip-ID register and expected value




CCI controller

	

Hardware controller instance




CCI master

	

Bus/master index




I2C address

	

Correct 7-bit address




CSIPHY

	

Physical CSI interface index




CSI lanes

	

Number, mapping and polarity




MCLK

	

Clock output and frequency




Reset GPIO

	

Pin and active polarity




Power rails

	

Resource names, voltages and sequence




Link frequency

	

Sensor-mode MIPI rate




Bayer order

	

RGGB, GRBG, GBRG or BGGR




EEPROM

	

Calibration interface




Actuator

	

Autofocus controller




OIS

	

Stabilization controller




Orientation

	

Physical rotation and mirroring

Extract information from the working HyperOS installation

Our advantage is that the same phone already has a fully functioning camera stack under HyperOS.

Start with read-only collection while booted into Android:

Bash
adb shell getprop > pudding-properties.txt

adb shell dumpsys media.camera > pudding-camera-dump.txt

adb shell 'ls -R /vendor/etc/camera /odm/etc/camera 2>/dev/null' \
    > pudding-camera-configs.txt

adb shell 'ls /vendor/lib64/hw/*camera* 2>/dev/null'

adb shell 'ls /vendor_dlkm/lib/modules/*cam* 2>/dev/null'

adb shell 'ls /odm/lib64/camera /vendor/lib64/camera 2>/dev/null'

With root:

Bash
adb shell su -c dmesg > pudding-dmesg.txt

adb shell su -c \
    'ls -R /sys/firmware/devicetree/base' \
    > pudding-devicetree-files.txt

Collect the device tree:

Bash
adb exec-out su -c \
    'tar -C /sys/firmware/devicetree/base -cf - .' \
    > pudding-live-dt.tar

On the development machine, if the archive is valid:

Bash
mkdir pudding-live-dt

tar -xf pudding-live-dt.tar -C pudding-live-dt

dtc -I fs -O dts \
    pudding-live-dt \
    > pudding-live.dts

Then inspect the relevant nodes:

Bash
rg -ni \
    'camera|camcc|cam_cci|csiphy|csid|vfe|ife|cpas|camnoc|actuator|eeprom|ois' \
    pudding-live.dts

Some sensor initialization tables may reside in proprietary camera configuration binaries rather than the device tree. In that case, the device tree identifies the hardware topology, but additional analysis of the locally extracted vendor configuration is needed.

Do not perform blind I2C scans across camera buses while Android's camera driver owns the hardware.

6. What our repository already has

Our repository README establishes that we are using a derivative of the ios-hyper kernel infrastructure and have an existing GPU/IOSurface implementation. 
GitHub

That substantially reduces the amount of infrastructure we need to build.

Component

	

Current assessment




SM8850 XNU platform

	

Present




Loader and boot process

	

Present




GPU stack

	

Present




MiniIOSurface

	

Present




MiniIOMobileFramebuffer

	

Present




YUV layer presentation

	

Under development




Camera.app shim

	

Present per supplied context




Capture daemon shim

	

Present per supplied context




Qualcomm camera kernel driver

	

Requires archive inspection




Camera user/kernel ABI

	

Requires inspection




Pudding sensor definitions

	

Not established




Camera clock/power configuration

	

Not established




Custom ISP implementation

	

Requires inspection




Physical RAW capture

	

Not established




Native camera preview

	

Not established




Photo/video capture

	

Not established

The most promising possibility is that the kernel camera driver and capture shims are already inherited from an earlier version of ios-hyper, but are disabled because Pudding has no valid camera configuration.

If that is the case, this project could be considerably smaller than a full camera-driver port.

We need to determine whether we have a missing driver, a missing board configuration, or an existing driver incompatible with our sensor modules.

Those are three very different engineering problems.

7. Exact source audit to perform before implementation

The following commands will produce the missing source inventory without requiring a complete manual review of either repository.

Audit ios-hyper
Bash
git clone https://github.com/melvincarroz/ios-hyper.git

cd ios-hyper

git rev-parse HEAD

git ls-tree -r --name-only HEAD |
    grep -Ei \
    'camera|capture|camapp|camcc|csiphy|csid|vfe|cci|sensor|isp|cpas|camnoc'

Find camera-related commits:

Bash
git log --all --oneline -i \
    --grep='camera\|capture\|sensor\|csiphy\|isp\|camcc'

Find implementation symbols and device interfaces:

Bash
git grep -n -i -E \
    'cameracaptured|libhakios-capture|libhakios-camapp|/dev/.*cam|CAMCC|CSIPHY|CSID|RAW10|RAW12'

Find userland image transport:

Bash
git grep -n -E \
    'CVPixelBufferCreate|CMSampleBufferCreate|IOSurfaceCreate|CMVideoFormatDescriptionCreate|kCVPixelFormatType_420'

Find board-specific sensor configuration:

Bash
git branch -a

git ls-tree -r --name-only origin/devices |
    grep -Ei 'popsicle|pandora|camera|sensor|sm8850'
Audit our pinned Pudding revision
Bash
git clone \
    https://github.com/Ilya0khiriv/ios27-pudding-port.git

cd ios27-pudding-port

git checkout a7278d7

git ls-tree -r --name-only HEAD |
    grep -Ei 'camera|capture|camapp|sensor|isp|camcc'

tar -tzf sources/kernel-src.tar.gz |
    grep -Ei 'camera|capture|camcc|csiphy|csid|vfe|cci|isp|cpas'

Extract the kernel into a separate directory:

Bash
mkdir -p /tmp/pudding-camera-audit

tar -xzf sources/kernel-src.tar.gz \
    -C /tmp/pudding-camera-audit

rg -n -i \
    'camera|csiphy|camcc|cam_cci|cameracaptured|raw10|cpas' \
    /tmp/pudding-camera-audit

Inspect the build configuration:

Bash
rg -n -i \
    'camapp|capture\.dylib|cameracaptured|camera=|camera_' \
    init scripts kernel boot
Compare against the original base revision

Because our README references hyper-90a5447, first determine whether that commit exists in the reference repository.

Bash
cd ios-hyper

git cat-file -t 90a5447

If it exists:

Bash
git diff --name-status 90a5447..HEAD |
    grep -Ei 'camera|capture|camapp|camcc|csiphy|isp'

This will identify the actual camera changes made since our kernel's base revision.

I would use this comparison to build a selective import patch rather than merging the entire modern ios-hyper tree.

8. Concrete implementation roadmap

The following stages deliberately isolate hardware acquisition from iOS framework integration. Otherwise, a black preview could be caused by dozens of unrelated components.

Camera bring-up milestones
0/11
Milestones completed
Complete source audit and dependency comparison
Identify one Pudding sensor and its wiring
Power sensor and verify chip ID
Receive CSI packets and one RAW frame
Establish continuous RAW capture
Produce correct SDR NV12 frames
Integrate capture daemon and IOSurface
Open native Camera.app preview
Capture and save a photograph
Record and save H.264 video
Add remaining cameras and advanced features
Stage 0 — Establish a stable baseline

Complete the SIM and GPU work first.

Freeze a known-good Pudding build and create a dedicated branch:

Bash
git checkout -b camera-bringup a7278d7

Once the SIM/GPU fixes are stable, update this branch's base to that known-good revision.

The camera driver should initially be disabled by default, with an explicit boot argument to enable it.

Proposed argument:

Plain text
camera=1

Check whether ios-hyper already defines a camera boot argument before introducing a new one.

Stage 1 — Port the board configuration

Use the working Popsicle camera configuration as a structural reference, not as a source of Pudding electrical parameters.

A possible organization would be:

Plain text
devices/pudding/
    board.dts
    soc.dtsi
    camera.dtsi

camera.dtsi is a proposed new file, not a verified existing path.

Conceptually, it should describe:

dts
camera {
    status = "disabled";

    sensor@0 {
        /* Actual Pudding values required:
         * sensor ID
         * CCI bus and address
         * CSIPHY instance
         * CSI lane configuration
         * GPIOs
         * clock
         * power supplies
         * orientation
         */
    };
};

Use the reference project's actual board schema when it has been inspected.

Do not enable the camera until its electrical configuration has been verified against HyperOS.

Stage 2 — Sensor probe

Port or enable only enough hardware support to read the sensor's chip ID.

The expected diagnostic output should resemble:

Plain text
camera: probe sensor 0
camera: regulators enabled
camera: mclk enabled
camera: reset released
camera: CCI transaction successful
camera: chip ID verified
camera: probe complete

These are proposed log messages.

At this stage, there should be no CSI streaming, no ISP processing and no interaction with Camera.app.

If the chip-ID read fails, investigate power, clock, GPIO and CCI configuration before proceeding.

Stage 3 — First RAW frame

Configure the minimum acquisition path:

Plain text
Sensor
  → MIPI CSI-2
  → CSIPHY
  → CSID
  → VFE/IFE raw output
  → DMA buffer

Start with a low-resolution sensor mode that is explicitly supported by the sensor.

Suggested targets:

Parameter

	

Initial target




Resolution

	

640×480 or 1280×720




Frame rate

	

10–15 FPS




Pixel format

	

Sensor-supported RAW10




Camera count

	

One




HDR

	

Disabled




Autofocus

	

Fixed position




Stabilization

	

Disabled




Capture mode

	

Single frame initially

The exact sensor mode must come from a valid register table. Arbitrarily requesting a resolution does not configure a physical image sensor.

Export the first RAW frame and inspect it offline.

The acceptance criterion is a recognizable Bayer image that responds correctly to changes in the physical scene.

Stage 4 — Continuous RAW capture

Once a single frame works, implement or enable:

Frame completion interrupts.

Sequence numbers.

DMA buffer recycling.

Monotonic timestamps.

Frame-drop accounting.

Stream restart.

Clean shutdown.

Use a small bounded buffer ring, initially four to six buffers.

DMA buffer ownership lifecycle
A buffer must not return to FREE while the camera, ISP, GPU or downstream consumer still owns it.

The reference changelog specifically identifies previous problems involving repeated SMMU mappings, stale frame sequences after restart and fixed frame-wait timeouts. Those fixes should be included when importing the driver. 
GitHub

Stage 5 — Custom ISP and NV12 conversion

Reuse the reference ISP implementation if possible.

Initially target:

Plain text
RAW10 → SDR NV12 → IOSurface

Implement basic exposure and white balance only after static image conversion is correct.

The output format should be:

C
kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange

FourCC:

Plain text
420v

For an unpadded NV12 image:

Plane

	

Width

	

Height

	

Bytes per element




Y

	

W

	

H

	

1




UV

	

W/2

	

H/2

	

2

Actual row strides and plane offsets must come from the allocated surface rather than being inferred from width alone.

This is especially important given our current GPU work.

Stage 6 — Integrate the capture service

Only after a standalone test program can receive valid NV12 frames should we activate the native capture service integration.

The capture shim should handle:

Logical camera enumeration.

Supported format advertisement.

Session start and stop.

Frame delivery.

Sample-buffer timestamps.

Buffer lifetime management.

Still-image capture.

Camera position and orientation metadata.

Initially advertise exactly one camera and one or two supported formats.

Do not advertise features that are not implemented. Apple frameworks may select them automatically and enter unsupported paths.

Stage 7 — Native Camera.app

At this point, Camera.app should be able to:

Open without crashing.

Enumerate the camera.

Start a capture session.

Display a live preview.

Stop the session when dismissed.

Reopen without rebooting.

A successful preview should survive repeated backgrounding, foregrounding, locking and unlocking.

Stage 8 — Photography and video

For photography, initially capture a frame from the working preview pipeline and encode it as JPEG.

Later add a separate full-resolution still-capture mode.

For video, follow the reference project's H.264-first approach. Do not start with HEVC, Dolby Vision, HDR recording or ProRes.

The reference implementation has already encountered delayed software HEVC encoding and incomplete video files. Its H.264 path is therefore a useful starting point.

9. DMA and GPU performance requirements

This camera port will place sustained pressure on the same graphics and memory infrastructure currently being optimized.

Camera buffer bandwidth calculator
Resolution
1920 × 1080
Frame rate
30 FPS
Pixel format
Packed RAW10
NV12 / 420v
P010 / 10-bit YUV
BGRA8888
Additional full-frame copies

1

Image stream
93.3
MB/s
Estimated memory traffic
279.9
MB/s
Original stream write
93.3 MB/s
Additional copy traffic
186.6 MB/s
Estimates exclude alignment padding, ISP intermediate buffers, display reads, compression and cache effects. Each full copy incurs one read and one write.

The eventual optimized pipeline should avoid:

Plain text
Camera DMA
 → CPU copy
 → CPU conversion
 → CPU copy
 → GPU upload
 → GPU conversion
 → Display

Prefer:

Plain text
Camera DMA buffer
 → GPU/custom ISP processing
 → Shared NV12 IOSurface
 → GPU compositor or DPU

This requires explicit synchronization and compatible memory mappings. Sharing an allocation does not automatically make it coherent or safe to access concurrently.

10. Major pitfalls

Symptom

	

Likely causes




Sensor ID reads 0x00 or 0xff

	

Power, reset, MCLK, CCI configuration




Sensor acknowledges but no frames

	

Incorrect mode table or stream-start sequence




CSI CRC/ECC errors

	

Lane mapping, PHY timing, link frequency




CSI packets but no DMA completion

	

CSID/VFE routing or interrupt configuration




SMMU translation fault

	

Incorrect stream ID, IOVA or mapping permissions




First frame works, subsequent frames fail

	

Buffer recycling or interrupt acknowledgement




RAW image has diagonal corruption

	

Packing or row-stride mismatch




Image is purple or green

	

Bayer order or UV plane ordering




Image is washed out

	

Full-range/video-range mismatch




Preview freezes after seconds

	

Buffer ownership, queue starvation or deadlock




Camera works only once per boot

	

Incomplete shutdown or stale driver state




Preview works but shutter hangs

	

Still-capture callback or format negotiation




Video file is empty

	

Encoder startup, timestamps or finalization




Camera.app crashes immediately

	

Private ABI mismatch or unsupported capabilities

SMMU and DMA

This is probably the most dangerous kernel-level area.

We must verify:

Camera hardware stream IDs.

The SMMU instance used by the camera subsystem.

Translation context configuration.

DMA address-width restrictions.

Mapping permissions.

Cache coherency.

TLB invalidation.

Mapping and unmapping lifetimes.

Do not assume that a GPU IOVA is valid for camera DMA. Different hardware clients can use different address spaces.

Also, XNU's VM page size and the SMMU translation granule may differ. The mapping code must explicitly handle this.

Clock and regulator handling

Camera power-up should be transactional.

If any stage fails, release successfully acquired resources in reverse order. A failed clock enable must not leave the sensor's analog supply active indefinitely.

The reference changelog contains fixes for incorrectly retained RPMh votes and invalid camera configuration indices. Import these robustness changes alongside the functional code.

Private iOS ABI differences

Even if the physical camera driver works perfectly, a shim built for iOS 27.0 may not work unchanged on 27.3.

Check:

Objective-C class availability.

Selector signatures.

Private C function exports.

Structure layouts.

Callback ownership conventions.

XPC message schemas.

Mach service names.

arm64e pointer authentication.

Avoid hard-coded function offsets where symbol-based resolution or runtime inspection is possible.

10-bit and HDR

Keep these disabled initially.

RAW10 acquisition does not require a 10-bit preview. The custom ISP can convert RAW10 sensor data to an ordinary 8-bit SDR NV12 surface.

Adding P010 or Apple-specific 10-bit formats prematurely would introduce another set of GPU, IOSurface and CoreMedia compatibility problems.

11. Proposed file organization

If our existing kernel archive lacks a sufficiently modular camera implementation, I would organize the new work approximately as follows.

These are proposed paths, not claims about existing repository files.

Plain text
kernel/
├── drivers/board/
│   ├── camera.c
│   ├── camera.h
│   ├── camera_power.c
│   ├── camera_cci.c
│   ├── camera_csi.c
│   ├── camera_vfe.c
│   └── camera_sensor_pudding.c
│
├── iokit/Kernel/
│   ├── MiniIOSurface.cpp
│   └── MiniIOMobileFramebuffer.cpp
│
└── bsd/dev/board/
    └── camera_dev.c

devices/pudding/
└── camera.dtsi

userland/
├── camera/
│   ├── camera_backend.c
│   ├── camera_isp.c
│   ├── camera_buffers.c
│   └── camera_test.c
│
└── shims/
    ├── capture.m
    └── camapp.m

scripts/
├── camera-audit.sh
└── camera-diagnostics.sh

However, if ios-hyper already provides an equivalent architecture, retain its existing names and ABI. There is little benefit in renaming and restructuring working camera code during the initial port.

12. Verification and acceptance criteria

I would establish the following engineering targets.

Test

	

Pass criterion




Sensor probe

	

Correct chip ID on 10 consecutive cold boots




RAW capture

	

Recognizable, uncorrupted image




Continuous streaming

	

10 minutes without a stalled stream




Stream restart

	

100 start/stop cycles without reboot




SMMU

	

No translation faults




DMA

	

No writes outside allocated buffers




Memory

	

No sustained growth across capture sessions




NV12 conversion

	

Correct colour, crop and orientation




Camera.app

	

Opens and displays live preview




Preview performance

	

Sustained 30 FPS at supported resolution




Still capture

	

Valid JPEG saved to Photos




Video capture

	

Playable H.264 recording with correct duration




Privacy

	

Unauthorized applications cannot access camera




Thermal

	

No uncontrolled heating or retained power votes




Regression

	

SIM, GPU, Wi-Fi and audio continue working

The numeric thresholds are proposed engineering acceptance targets, not measurements from either repository.

For the first camera test build, add per-second aggregate diagnostics instead of printing every frame:

Plain text
camera: sensor=0 fps=29.97
camera: sof=300 eof=300 dma=300
camera: dropped=0 crc=0 ecc=0
camera: smmu_faults=0
camera: isp_avg_ms=4.2
camera: queue_depth=2
camera: buffers_in_use=3/6

Per-frame serial logging can itself introduce enough latency to distort camera performance measurements.

13. Estimated development complexity

There are three plausible scenarios.

Scenario A — Existing driver, different sensor configuration

1–2 weeks

Camera backend and capture shims already work; primarily board and sensor adaptation.

Scenario B — Selective camera-stack transplant

3–6 weeks

Kernel dependencies, new sensor support and iOS 27.3 shim adaptation required.

Scenario C — Major camera backend redevelopment

2–4+ months

Unsupported sensor modules, incomplete register tables or substantial capture-service incompatibility.
Rough planning estimates, assuming regular development and access to the physical phone. Not repository-derived forecasts.

Given the common SoC, common kernel lineage and existence of camera shims, Scenario A or B is worth investigating first.

14. Reference resources

melvincarroz/ios-hyper

Working Popsicle camera implementation and primary reference.

ios-hyper CHANGELOG.md

Camera fixes, performance improvements, kernel restructuring and hardware portability information.

Ilya0khiriv/ios27-pudding-port

Our target kernel, loader, GPU and userland integration.

liuran001/pandora-ios

Useful secondary reference for adapting the same platform to another Xiaomi 17 board.

yechenan/ios27-xiaomi17-pudding

Original Pudding port and potential source of device-specific hardware configuration.

15. Final recommendation

I would prioritize the work in this order:

Plain text
SIM stability
    ↓
GPU YUV presentation performance
    ↓
Camera source audit
    ↓
Pudding sensor identification
    ↓
Selective import of ios-hyper camera backend
    ↓
One physical RAW frame
    ↓
Continuous RAW streaming
    ↓
NV12 / IOSurface
    ↓
cameracaptured
    ↓
Camera.app
    ↓
Photography and video
    ↓
Additional cameras, AF, OIS and HDR

The most encouraging finding is that we are not starting from zero. A related SM8850 device already has a reported working camera implementation under iOS 27, including native camera integration and video recording.

The next concrete engineering task is to determine exactly why camera support is disabled on Pandora and whether that same limitation applies to Pudding. That may reveal the precise boundary between the reusable Qualcomm camera driver and the missing sensor-specific configuration.

For a definitive file-by-file transplant plan, I would need the two repository snapshots, including sources/kernel-src.tar.gz, or the outputs of the source-audit commands in Section 7. Without those, the architecture and implementation roadmap above are actionable, but the exact camera source files, function-level changes and commit selection remain unverified.
