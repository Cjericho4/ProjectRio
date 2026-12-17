# Check Vulkan presentation and shutdown on Linux

Use a private test profile. Select Vulkan. Enable the submission thread.
Use the same graphics driver and game image for each run.

## Check access to the swap chain

1. Install the Khronos validation layer. Confirm that the Vulkan loader can find it.
2. Start Rio with the validation layer.

   ```sh
   VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation dolphin-emu -u "$profile" -b -e "$image" >validation.log 2>&1
   ```

3. Check the process maps for `libVkLayer_khronos_validation.so`. Discard the run if the layer did not load.
4. Wait for frames to appear. Resize the render window. Stop emulation during playback.
5. Check the exit status. Check the log for `Validation Error`, `THREADING ERROR` and `VUID`.
6. Repeat at least five times. Keep a separate log for each run.

Expect a clean exit and no validation errors. A clean exit alone can hide concurrent access.
Check for calls to `vkAcquireNextImageKHR` during a presentation on the same swap chain.

## Check the NetPlay lifecycle

1. Start a private match. Use the Vulkan peer as the guest.
2. Let the game reach its natural end. Check the final score on each peer.
3. Stop emulation on the host. Check that the guest returns to the lobby.
4. Restore the starting HUD on each peer. Check the controller ports and Fast Reset.
5. Start another game in the same lobby. Stop emulation. Check both peers again.

The host must serialize presentation and acquisition on a swap chain.
A completion flag can refer to an earlier frame if the caller waited while the worker set the flag.
Wait for the submission queue before the next acquisition.
At shutdown, drain the queue before the device idle check.
A device idle check cannot account for work that the CPU has yet to submit.
