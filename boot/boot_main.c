/* The official BSP supplies SPI reads; all boot code/data/stack stay on chip. */
#include "bsp.h"
#include "spiFlash.h"
#include "image_contract.h"
#ifndef BOOT_CANDIDATE_FLASH_LIMIT
#error "Provide independently verified flash capacity; this candidate has no default"
#endif
#ifndef BOOT_CANDIDATE_APP_SLOT_END
#error "Provide reviewed exclusive App slot end; capacity alone is insufficient"
#endif
_Static_assert(BOOT_CANDIDATE_FLASH_LIMIT <= 0x01000000u, "24-bit SPI range");
_Static_assert(BOOT_CANDIDATE_APP_SLOT_END <= BOOT_CANDIDATE_FLASH_LIMIT, "App slot exceeds Flash");
_Static_assert(BOOT_CANDIDATE_APP_SLOT_END > BI_FLASH_START + BI_HEADER_BYTES, "Empty App slot");

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define APP_ENTRY UINT32_C(0x1000)
/* NEW header-bearing image format; incompatible with old bare BIN. */
static int candidate_flash_read(void *ctx,uint32_t address,uint8_t *dst,uint32_t size) {
    (void)ctx;
    /* Vendor SPI routine returns void; successful return is NOT transport CRC.
     * Header and complete payload CRC reject corruption before entry. */
    spiFlash_f2m(SYSTEM_SPI_0_IO_CTRL,0,address,(uint32_t)(uintptr_t)dst,size);
    return 1;
}

_Static_assert(SYSTEM_RAM_A_CTRL == 0xf9000000 && SYSTEM_RAM_A_SIZE == 4096,
               "Recheck boot RAM and linker");
_Static_assert(SYSTEM_SPI_0_IO_CTRL == 0xf8014000, "Recheck SPI mapping");

volatile uint32_t boot_magic, boot_stage, boot_mcause, boot_mepc, boot_mtval;

__attribute__((noinline)) void boot_wait_ddr(void)
{
    /* No DDR access, delay estimate or debugger action can release this wait. */
    while ((REG(0xf8100204u) & 1u) == 0) { }
    __asm__ volatile("fence iorw, iorw" ::: "memory");
}

void boot_main(void)
{
    boot_magic = UINT32_C(0x424f5431); /* BOT1 */
    boot_stage = 1;
    boot_wait_ddr();
    /* Same supported hardware profiles as the actual application: no unknown CAPS. */
    const uint32_t caps = REG(0xf8100134u);
    if (REG(0xf8100130u) != UINT32_C(0x424c5431) ||
        (caps != UINT32_C(0xdff))) {
        boot_stage = 0xe1;
        for (;;) { }
    }
    boot_stage = 2;
    spiFlash_init(SYSTEM_SPI_0_IO_CTRL, 0);
    spiFlash_wake(SYSTEM_SPI_0_IO_CTRL, 0);
    spiFlash_exit4ByteAddr(SYSTEM_SPI_0_IO_CTRL, 0);
    boot_stage = 3;
    BiImage image;
    BiResult result=bi_load(candidate_flash_read,0,BOOT_CANDIDATE_APP_SLOT_END,
                            (uint8_t *)(uintptr_t)APP_ENTRY,&image);
    if(result!=BI_OK){boot_stage=0xe200u+(uint32_t)result;for(;;){}}
    boot_stage = 4;
    /* Same BSP D-cache invalidate opcode as the board-verified application;
     * its start.S also documents the I-cache invalidate opcode 0x0000100f. */
    __asm__ volatile("fence iorw, iorw\n.word 0x0000500f\n"
                     "fence iorw, iorw\n.word 0x0000100f\n"
                     "jr %0" :: "r"(APP_ENTRY) : "memory");
    __builtin_unreachable();
}
