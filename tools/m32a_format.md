# M32A Binary Format (v1)

Compact animation format for 32x8 matrix (4 MAX7219 modules).

## Layout

All values are little-endian unless noted.

- Bytes 0..3: magic `M32A` (`0x4D 0x33 0x32 0x41`)
- Byte 4: version (`0x01`)
- Byte 5: width (`32`)
- Byte 6: height (`8`)
- Byte 7: flags (reserved, `0`)
- Bytes 8..9: frame count (`uint16_t`)
- Next `frame_count * 2` bytes: durations in ms (`uint16_t` each)
- Next `frame_count * 8 * 4` bytes: frame pixel rows

Frame data order:
- for each frame
- for row `0..7`
- for module byte `0..3`

Each module byte uses bit `7..0` left-to-right for that module's 8 pixels, matching the app's `uint8_t [8][4]` row format.

## Size

`total_size = 10 + (frame_count * 2) + (frame_count * 32)`

## C Reader Skeleton

```c
#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint16_t duration_ms;
    uint8_t rows[8][4];
} m32a_frame_t;

int read_m32a(FILE *fp, m32a_frame_t *out_frames, uint16_t max_frames, uint16_t *out_count) {
    uint8_t header[10];
    if (fread(header, 1, sizeof(header), fp) != sizeof(header)) return -1;
    if (header[0] != 'M' || header[1] != '3' || header[2] != '2' || header[3] != 'A') return -2;
    if (header[4] != 1 || header[5] != 32 || header[6] != 8) return -3;

    uint16_t frame_count = (uint16_t)header[8] | ((uint16_t)header[9] << 8);
    if (frame_count > max_frames) return -4;

    for (uint16_t i = 0; i < frame_count; i++) {
        uint8_t d[2];
        if (fread(d, 1, 2, fp) != 2) return -5;
        out_frames[i].duration_ms = (uint16_t)d[0] | ((uint16_t)d[1] << 8);
    }

    for (uint16_t i = 0; i < frame_count; i++) {
        if (fread(out_frames[i].rows, 1, 8 * 4, fp) != 8 * 4) return -6;
    }

    *out_count = frame_count;
    return 0;
}
```
