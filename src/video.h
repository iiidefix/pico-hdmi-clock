#ifndef VIDEO_H
#define VIDEO_H

#include <stdbool.h>
#include <stdint.h>

#if VIDEO_720P
#define VIDEO_WIDTH 1280
#define VIDEO_HEIGHT 720
#elif VIDEO_800X480
#define VIDEO_WIDTH 800
#define VIDEO_HEIGHT 480
#else
#define VIDEO_WIDTH 640
#define VIDEO_HEIGHT 480
#endif
// 1 bit per pixel, 32 pixels per word. Bit 0 of a word is the leftmost pixel.
#define VIDEO_WORDS_PER_LINE (VIDEO_WIDTH / 32)

// Claims the video's DMA channels, so the Wi-Fi driver picks others. Call it
// before net_init().
void video_claim_dma(void);

// Sets the colours as RGB bit masks (4 red, 2 green, 1 blue, each at half
// brightness): `fg` for the lit pixels, `bg` for the dark ones. Call it before
// video_run().
void video_set_colours(uint8_t fg, uint8_t bg);

// Starts the video output. Call it on the core that must serve the video
// interrupt. It does not return.
void video_run(void);

// The framebuffer to draw into. A set bit is a white pixel.
uint32_t *video_back_buffer(void);

// Shows the back buffer from the next frame on. Returns after the swap.
void video_present(void);

// Connects the HSTX output to the pins (on) or leaves the pins floating (off).
// The video keeps running inside the chip either way.
void video_set_output(bool on);

#endif
