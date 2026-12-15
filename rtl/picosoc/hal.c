// Freestanding RV32I. SRAM 0..2047 holds code, 2048..2175 is scratch.
typedef unsigned int u32;
#define REG(address) (*(volatile u32 *)(address))
#define UART_DIV REG(0x02000004)
#define UART_TX  REG(0x02000008)
#define INPUT    REG(0x03000000)
#define RESULT   REG(0x03000004)

static inline void uart_init(u32 divisor) { UART_DIV = divisor; }
static inline void uart_putc(unsigned char value) { UART_TX = value; }

__attribute__((noreturn)) void _start(void) {
    volatile u32 *scratch = (volatile u32 *)2048;
    u32 seed = INPUT;
    u32 divisor = 6 + (seed & 7);
    uart_init(divisor);
    for (u32 i = 0; i < 32; ++i)
        scratch[i] = seed ^ (i | i << 8 | i << 16 | i << 24);
    u32 errors = UART_DIV != divisor;
    for (u32 i = 32; i; --i)
        errors |= scratch[i-1] ^ (seed ^ ((i-1) | (i-1) << 8 | (i-1) << 16 | (i-1) << 24));
    uart_putc(seed);
    RESULT = errors ? 0 : (seed ^ 0xa55a5aa5u);
    for (;;) {}
}
