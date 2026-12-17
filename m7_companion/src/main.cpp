// Copyright 2026 by Frobenius Norm LLC 2026-12-14
//! the M7 companion.  Writes the M4 target's filesystem seed to /lfs, unmounts it, starts
//! the M4, and waits for the M4's boot handshake.  With none in LL_M4_UP_SECONDS -- an M4 image that
//! never reached LambLisp's setup -- it takes the USB port itself and prints the last boot stage the
//! M4 recorded, once a second, until a 1200-baud touch sends it to the Arduino bootloader.
#include <zephyr/kernel.h>
#include <zephyr/irq.h>
#include <zephyr/fs/fs.h>
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/sys/iterable_sections.h>
#include <stdio.h>
#include <soc.h>
#include <stm32_ll_rcc.h>
#include <stm32_ll_utils.h>
#include "../../src/ll_zephyr_link.h"

extern "C" int ll_zephyr_fs_seed(void);

//! The handshake word: below the fault record and console ring at the top of SRAM4.  The M4 writes
//! it in LambPlatform::begin() (src/ll_platform_Zephyr.cpp, LL_M4_HANDSHAKE); keep the two equal.
#define LL_M4_HANDSHAKE  ((volatile uint32_t *) (0x38000000u + 0x10000u - 4096u - 256u - 16u))
#define LL_M4_STAGE      ((volatile uint32_t *) (0x38000000u + 0x10000u - 4096u - 256u - 12u))   //!< the M4's last init mark: LEVEL*1000 + priority
#define LL_M4_UP_MAGIC   0x4D345550u                     //!< "M4UP"
#define LL_M4_UID        ((volatile uint32_t *) (0x38000000u + 0x10000u - 4096u - 256u - 32u))  //!< 3 words: the chip UID, for the M4's USB serial
#define LL_M4_UP_SECONDS 30

FS_FSTAB_DECLARE_ENTRY(DT_NODELABEL(lfs1));

static void ll_to_bootloader(void)
{
  RCC->APB4ENR |= RCC_APB4ENR_RTCAPBEN;
  PWR->CR1     |= PWR_CR1_DBP;
  while (!(PWR->CR1 & PWR_CR1_DBP)) {}
  RTC->BKP0R = 0xDF59;                                   //!< the Arduino bootloader's "stay in DFU" magic
  __DSB();
  NVIC_SystemReset();
}

//! The M4 did not come up: report on USB.  The CDC device is set up at boot but not enabled
//! (CONFIG_CDC_ACM_SERIAL_ENABLE_AT_BOOT=n), so the port is the M4's until now.
static void ll_report_m4_failure(void)
{
  static const char *const level_name[] = { "never started", "PRE_KERNEL_1", "PRE_KERNEL_2", "POST_KERNEL", "APPLICATION" };
  const struct device *con = DEVICE_DT_GET(DT_NODELABEL(board_cdc_acm_uart));
  STRUCT_SECTION_FOREACH(usbd_context, ctx) { (void) usbd_enable(ctx); }
  char line[160];
  for (;;) {
    const uint32_t st = *LL_M4_STAGE, hs = *LL_M4_HANDSHAKE;
    const int n = snprintf(line, sizeof(line), "LL-M4-COMPANION: the M4 did not reach LambLisp in %d s; last init mark passed: %s priority %u; handshake 0x%08x\r\n",
                           LL_M4_UP_SECONDS, st / 1000 < 5 ? level_name[st / 1000] : "?", (unsigned) (st % 1000), (unsigned) hs);
    for (int i = 0; i < n; i++) uart_poll_out(con, line[i]);
    for (int i = 0; i < 10; i++) {
      uint32_t baud = 0, dtr = 0;
      (void) uart_line_ctrl_get(con, UART_LINE_CTRL_DTR, &dtr);
      if (uart_line_ctrl_get(con, UART_LINE_CTRL_BAUD_RATE, &baud) == 0 && baud == 1200 && !dtr) ll_to_bootloader();
      k_sleep(K_MSEC(100));
    }
  }
}

int main(void)
{
  SCB_CleanInvalidateDCache();                           //!< the bootloader leaves the D-cache on; the
  SCB_DisableDCache();                                   //!< M4 must see this core's writes to SRAM4
  *LL_M4_HANDSHAKE = 0;                                  //!< SRAM keeps its contents over a reset
  *LL_M4_STAGE = 0;
  LL_M4_UID[0] = __builtin_bswap32(LL_GetUID_Word2());    //!< the M4 cannot read system memory; Zephyr's M7 hwinfo
  LL_M4_UID[1] = __builtin_bswap32(LL_GetUID_Word1());    //!< order, so the M4's USB serial equals the M7's
  LL_M4_UID[2] = __builtin_bswap32(LL_GetUID_Word0());
  ll_zephyr_fs_seed();
#if LL_SEED_ONLY
  fs_unmount(&FS_FSTAB_ENTRY(DT_NODELABEL(lfs1)));
  ll_to_bootloader();
#endif
  fs_unmount(&FS_FSTAB_ENTRY(DT_NODELABEL(lfs1)));       //!< the M4 mounts it next
  //! Both cores' NVICs see a shared peripheral's interrupt.  The M4's QSPI driver waits forever for its
  //! own, and this core's still-live QSPI handler would take and clear it first.
  irq_disable(DT_IRQN(DT_NODELABEL(quadspi)));
  //! ES0445 erratum 2.3.14: the M4's byte and half-word reads of FMC memory (the SDRAM) are widened
  //! into unaligned FMC accesses by the AHB-to-AXI conversion, and return the wrong bytes.  The fix is
  //! RD_INC_OVERRIDE (bit 0) in AXI_INI1_FN_MOD_AHB, which only this core can write.
  GPV->AXI_INI1_FN_MOD_AHB |= 1u;
  if (ll_m4_boot_addr_set() != 0) printk("LambLisp M7 companion: could not set the M4's boot address\n");
  LL_RCC_ForceCM4Boot();
  for (int i = 0; i < LL_M4_UP_SECONDS * 10; i++) {
    if (*LL_M4_HANDSHAKE == LL_M4_UP_MAGIC) { for (;;) k_sleep(K_FOREVER); }
    k_sleep(K_MSEC(100));
  }
  ll_report_m4_failure();
  return 0;
}
