/* Incrusta los paquetes de assets y de audio dentro del ELF. */
    .section .rodata
    .balign 128
    .global assets_blob
assets_blob:
    .incbin "assets/assets.bin"
    .balign 128
    .global audio_blob
audio_blob:
    .incbin "assets/audio.bin"
    .balign 16
