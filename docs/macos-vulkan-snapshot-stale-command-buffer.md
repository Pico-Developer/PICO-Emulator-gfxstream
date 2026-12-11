# macOS Vulkan Snapshot Restore: Stale Command Buffers

## Overview

This document explains a macOS-only Vulkan snapshot restore issue that showed up
after cherry-picking recent upstream gfxstream snapshot patches.

The visible symptom was:

```text
[mvk-error] VK_NOT_READY: Command buffer does not support execution more that once.
WARNING | dispatchVkQueueSubmit failed: VK_NOT_READY [1]
```

The failure happened when the emulator booted from a snapshot on macOS with
MoltenVK enabled.

## Short Version

The failing command buffers were not newly recorded command buffers created after
snapshot load.

They were old guest-visible `VkCommandBuffer` objects that:

1. already existed before the snapshot was saved,
2. were recreated as Vulkan objects during snapshot load, but
3. did not have their host-side recorded contents fully rebuilt after load.

After restore, the guest still believed those command buffers were valid and
could still be submitted. On the host side, however, the recreated command
buffer no longer represented the same executable state as before snapshot save.
MoltenVK then rejected the submit and reported that the command buffer could not
be executed again.

## What "Stale Command Buffer" Means Here

In this document, a stale command buffer means:

- the command buffer handle is alive after snapshot load,
- the host object backing that handle was recreated during load,
- but the host command buffer has not been re-recorded through a new
  `vkBeginCommandBuffer()`, `vkResetCommandBuffer()`, or
  `vkQueueFlushCommandsGOOGLE()` after load,
- and the guest still tries to submit it as if it were the same recorded command
  buffer from before snapshot save.

This is not a use-after-free bug. The handle exists. The problem is that the
restored host state does not match the guest's expectation for that handle.

## Where These Command Buffers Come From

These command buffers come from guest Vulkan state that was already alive before
the snapshot was saved.

During snapshot load, gfxstream clears its in-memory tracking and enters loading
mode:

- `VkDecoderGlobalState::load()` calls `clearLocked()`
- then sets `mSnapshotState = SnapshotState::Loading`

During reconstruction, `vkAllocateCommandBuffers()` is replayed for command
buffers that were still alive at save time. That recreates host-side Vulkan
command buffer objects for the same guest-visible handles.

So the stale command buffers are:

- not host-only internal one-off objects,
- not newly allocated command buffers created by post-restore guest work,
- but command buffers that existed before save and were recreated during load.

## Why Snapshot Load Does Not Fully Rebuild Them

The command buffer object itself is recreated, but its executable recording state
is not fully reconstructed in the current implementation.

Important details:

1. `VkDecoderSnapshot::vkAllocateCommandBuffers()` tracks creation of command
   buffers in snapshot reconstruction.
2. `VkDecoderSnapshot::vkBeginCommandBuffer()` and
   `VkDecoderSnapshot::vkEndCommandBuffer()` try to record command buffer
   modifications through `forEachHandleAddModifyApi()`.
3. `VkReconstruction::forEachHandleAddModifyApi()` is currently an empty
   implementation in this tree.
4. `VkDecoderSnapshot::vkQueueFlushCommandsGOOGLE()` is also currently empty.
5. `VkDecoderSnapshot::vkQueueSubmit()` is also empty.

The result is that snapshot reconstruction can recreate the command buffer
object, but it does not rebuild the full host-side recording/execution state
that the guest later assumes still exists.

## Detailed Example

The easiest way to understand the bug is to look at one command buffer across
save and restore.

Assume the guest creates a command buffer called `CB_A`.

### Before Snapshot Save

The guest performs:

```cpp
vkAllocateCommandBuffers(..., &CB_A);
vkBeginCommandBuffer(CB_A, ...);
vkCmdCopyBuffer(CB_A, ...);
vkEndCommandBuffer(CB_A);
vkQueueSubmit(queue, 1, &submitInfoForCBA, fence);
```

At this point:

- guest believes `CB_A` is a valid command buffer object,
- host also has a corresponding Vulkan command buffer,
- the host command buffer has already been recorded and submitted.

### Snapshot Save

When the snapshot is saved:

- guest memory/state is saved,
- guest-side Vulkan object identity is preserved,
- the fact that `CB_A` exists is preserved,
- but the host-side "recorded executable command stream" for `CB_A` is not
  rebuilt later from a full command buffer reconstruction path.

This is the key mismatch.

### Snapshot Load

When loading the snapshot:

1. gfxstream clears its old host-side tracking state,
2. enters `SnapshotState::Loading`,
3. replays object creation APIs,
4. replays `vkAllocateCommandBuffers(...)` for `CB_A`.

So after load:

- guest still sees `CB_A`,
- host now has a newly recreated Vulkan command buffer object for `CB_A`,
- but that host object is not equivalent to the previously recorded command
  buffer from before save.

It is best to think of it as:

- same guest-visible handle,
- newly recreated host object,
- missing equivalent post-load recording state.

### After Snapshot Load

Now suppose the guest continues running and submits `CB_A` again without
re-recording it first:

```cpp
vkQueueSubmit(queue, 1, &submitInfoForCBA, fence);
```

From the guest point of view, this can look valid because:

- the handle still exists,
- the guest restored the same object graph from snapshot,
- higher level guest logic may still consider `CB_A` reusable or pending.

But from the host point of view, the current backing command buffer object was
only recreated during load. It has not been rebuilt into the same executable
state expected by the guest.

That is why the command buffer is stale.

## Why MoltenVK Reports "Cannot Execute More Than Once"

MoltenVK is stricter about command buffer execution state, especially around
command buffers that have already been used in one-time style submission flows.

Once the guest submits a stale restored command buffer, MoltenVK sees a command
buffer whose host-side execution state does not match what the guest expects.
Instead of silently accepting it, MoltenVK returns:

```text
VK_NOT_READY: Command buffer does not support execution more that once.
```

That is why the issue was reliably visible on macOS.

## Runtime Evidence Collected During Debugging

The failing command buffer repeatedly appeared in submit without any new
recording activity after snapshot load:

- `boxedCommandBuffer = 9570157798097463`
- `commandBuffer = 44533471512`

Observed behavior:

- it appeared in `vkQueueSubmit()` after snapshot load,
- it failed repeatedly,
- there was no matching new `vkBeginCommandBuffer()`,
- there was no matching new `vkResetCommandBuffer()`,
- there was no matching new `vkQueueFlushCommandsGOOGLE()`,
- other healthy command buffers in the same time window did show fresh
  post-load recording activity before submit.

This strongly indicates that the failing command buffer came from snapshot
reconstruction and was submitted in a stale state rather than being freshly
recorded after restore.

## Why The Fix Does Not Re-Track `vkQueueFlushCommandsGOOGLE()`

It might be tempting to restore tracking for
`VkDecoderSnapshot::vkQueueFlushCommandsGOOGLE()`, but that was not the chosen
fix here.

The goal of this change was to stay aligned with the upstream gfxstream behavior
while fixing the local macOS failure mode.

The chosen fix is narrower:

- identify command buffers that are recreated during snapshot load,
- treat them as stale until the guest explicitly rebinds or re-records them,
- skip submitting those stale command buffers on macOS,
- allow them again as soon as new recording activity is observed.

This addresses the concrete broken state transition without changing upstream's
snapshot tracking direction for `vkQueueFlushCommandsGOOGLE()`.

## Implemented Fix

The local fix adds a per-command-buffer state:

- `needsRebindAfterSnapshotLoad`

Behavior:

1. If a command buffer is allocated while `mSnapshotState == Loading`, mark it
   as stale.
2. If that command buffer reaches `vkQueueSubmit()` or `vkQueueSubmit2()` on
   macOS before any new recording activity, filter it out from the submit.
3. If the guest later performs any of the following, clear the stale flag:
   - `vkBeginCommandBuffer()`
   - `vkResetCommandBuffer()`
   - `vkQueueFlushCommandsGOOGLE()`

This means:

- command buffers recreated only from snapshot load are blocked from reuse while
  still stale,
- command buffers that are actually re-recorded after restore become valid again.

## Why This Fix Works

It closes the exact mismatch between guest-visible object lifetime and host-side
command buffer state.

Before the fix:

- the guest could continue submitting a restored command buffer handle,
- even though the host had only recreated the object identity, not the expected
  executable recording state.

After the fix:

- those load-recreated command buffers are treated as invalid for submission
  until the guest performs fresh recording-related work,
- so MoltenVK never sees the invalid repeated execution of a stale command
  buffer.

## Key Code Locations

Relevant files in this tree:

- `host/vulkan/VkDecoderGlobalState.cpp`
- `host/vulkan/VkDecoderInternalStructs.h`
- `host/vulkan/VkDecoderSnapshot.cpp`
- `host/vulkan/VkReconstruction.h`

Key areas:

- snapshot load path enters `SnapshotState::Loading`
- command buffer allocation during load marks the command buffer as stale
- queue submit paths filter stale command buffers on macOS
- begin/reset/flush clear the stale state
- snapshot reconstruction currently does not fully rebuild command buffer modify
  state because `forEachHandleAddModifyApi()` is empty in this tree

## Takeaway

The root cause is not simply "vkQueueFlushCommandsGOOGLE() stopped being
tracked."

The deeper issue is:

- snapshot load recreates command buffer objects,
- but does not fully reconstruct the host-side recorded/executable state those
  guest handles still expect,
- so old restored command buffers can reach submit in a stale state,
- and MoltenVK rejects that state on macOS.

The local fix prevents those stale restored command buffers from being submitted
until the guest has re-recorded them.
