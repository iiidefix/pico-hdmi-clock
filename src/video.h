#ifndef VIDEO_H
#define VIDEO_H

#include <stdint.h>

#if VIDEO_720P
#define VIDEO_WIDTH 1280
#define VIDEO_HEIGHT 720
#else
#define VIDEO_WIDTH 640
#define VIDEO_HEIGHT 480
#endif
// 1 bit per pixel, 32 pixels per word. Bit 0 of a word is the leftmost pixel.
#define VIDEO_WORDS_PER_LINE (VIDEO_WIDTH / 32)

// Starts the video output. Call it on the core that must serve the video
// interrupt. It does not return.
void video_run(void);

// The framebuffer to draw into. A set bit is a white pixel.
uint32_t *video_back_buffer(void);

// Shows the back buffer from the next frame on. Returns after the swap.
void video_present(void);

#endif
