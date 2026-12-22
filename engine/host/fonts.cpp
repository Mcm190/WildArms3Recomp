// The menu's fonts, put into the program as they are (host/fonts; their licences, SIL OFL 1.1, lie next to them).
#if defined(__APPLE__)
#define FONT_SECTION ".section __DATA,__const\n"
#define FONT_NAME(n) "_" #n
#define FONT_END ".text\n"
#elif defined(_WIN32)
#define FONT_SECTION ".section .rdata,\"dr\"\n"
#define FONT_NAME(n) #n
#define FONT_END ".text\n"
#else
#define FONT_SECTION ".pushsection .rodata\n"
#define FONT_NAME(n) #n
#define FONT_END ".popsection\n"
#endif
#define FONT(name, file)                                                                                                       \
    __asm__(FONT_SECTION ".balign 16\n.globl " FONT_NAME(name) "\n" FONT_NAME(name) ":\n.incbin \"" PS2_FONT_DIR "/" file "\"\n.byte 0\n" FONT_END)
FONT(ps2_font_regular, "Inter-Regular.ttf");
FONT(ps2_font_bold, "Inter-SemiBold.ttf");
FONT(ps2_font_symbols, "promptfont.ttf");
