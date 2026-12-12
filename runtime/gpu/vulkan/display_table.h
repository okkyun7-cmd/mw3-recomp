#pragma once
#include <cstdint>

// The display's colour lookup table.
//
// The console's scanout hardware runs the front buffer through a 256-entry
// table of ten bits per channel before it reaches the screen, and the title
// fills that table -- MW2 writes all 256 entries three times in a run, and the
// curve is not the identity. Nothing between the title's last draw and a
// window here applied it, so every frame was shown with the tone curve the
// title intended left out.
//
// Vulkan has no fixed-function equivalent and `vkCmdBlitImage` cannot do a
// lookup, so this is a compute pass over the presented image.
namespace vk::display
{
    // The presented image has to be created with STORAGE usage for this.
    bool Initialise();
    void Shutdown();

    // True once the title has filled the table. Before that there is nothing to
    // apply and the frame goes out as it is.
    bool Ready();

    // Applies the table to `image` in place, in the frame's command buffer
    // (through the recorder, recorder.h). `layout` is the layout the image is
    // in on entry and is restored on exit.
    void Apply(void* image, uint32_t width, uint32_t height, int layout);

    // The same picture another way, for a chip that draws by tiles (a Mali
    // or an Adreno, renderer.cpp): the frame, sampled through the view `from` in
    // SHADER_READ_ONLY layout, drawn through the table over the whole of
    // `image` in one rendering instance, in place of a copy into it and the
    // compute pass over the copy -- which took a Mali-G57 with one shader
    // core 6 to 8 ms a frame and an Adreno 650 1.4 ms. `image` needs COLOR_ATTACHMENT usage, may be in
    // any layout and is left in TRANSFER_SRC. False, with nothing recorded,
    // while the title has filled no table or where the device cannot.
    bool Draw(void* from, void* image, uint32_t width, uint32_t height);
    // Before the first frame, where Draw will be used: the table is made to
    // be sampled.
    void WillDraw();

    void Report();
}
