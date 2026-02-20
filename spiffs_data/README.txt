Place your runtime animation file here before build/flash:

- Required file name: animation_32x8.m32a
- Source: export using tools/matrix_bitmap_editor.html (Save .m32a)

The build creates a SPIFFS image from this folder and flashes it to the "spiffs" partition.
At runtime, main.c loads /spiffs/animation_32x8.m32a and plays it.
If file loading fails, firmware falls back to built-in demo animation.
